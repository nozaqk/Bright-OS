#include "pkg.h"

#include "bpk_core.h"
#include "fs.h"
#include "fs_core.h"
#include "kprint.h"
#include "security.h"
#include "sha256.h"

/* Repository images embedded from the build (see the Makefile). */
extern const uint8_t _binary_hello_bpk_start[];
extern const uint8_t _binary_hello_bpk_end[];
extern const uint8_t _binary_catalog_txt_start[];
extern const uint8_t _binary_catalog_txt_end[];

#define REGISTRY_FILE "installed"
#define CATALOG_FILE  "catalog"

/* Non-zero magic keeps this object in .data (the kernel must not use .bss). */
static struct {
    uint64_t magic;
    const struct sec_policy *policy;
    const char *subject;
    uint8_t file[BPK_MAX_FILE_BYTES];
    char catalog[1024];
    char registry[1024];
    char registry_new[1024];
} g_pkg = { .magic = 0x504B470000000001ULL };

void pkg_set_policy(const struct sec_policy *policy, const char *subject)
{
    g_pkg.policy = policy;
    g_pkg.subject = subject;
}

static int str_eq(const char *a, const char *b)
{
    size_t i;

    for (i = 0; i < BPK_NAME_FIELD; i++) {
        if (a[i] != b[i]) return 0;
        if (a[i] == 0) return 1;
    }
    return 1;
}

static void str_copy(char *dst, const char *src)
{
    size_t i;

    for (i = 0; i < BPK_NAME_FIELD; i++) {
        dst[i] = src[i];
        if (src[i] == 0) break;
    }
}

static int in_list(char list[][BPK_NAME_FIELD], size_t n, const char *name)
{
    size_t i;

    for (i = 0; i < n; i++) {
        if (str_eq(list[i], name)) return 1;
    }
    return 0;
}

/* Reads a whole file. Returns its length, -1 if absent, -2 on I/O error or if it does not fit. */
static int read_file(const char *name, void *buf, size_t cap)
{
    int size = bfs_file_size(name);

    if (size == BFS_E_NOTFOUND) return -1;
    if (size < 0 || (size_t)size > cap) return -2;
    if (bfs_read_at(name, 0, (uint8_t *)buf, (uint32_t)size) != size) return -2;
    return size;
}

static int digest_equal(const uint8_t a[32], const uint8_t b[32])
{
    size_t i;

    for (i = 0; i < 32; i++) {
        if (a[i] != b[i]) return 0;
    }
    return 1;
}

static int map_txn_error(int r)
{
    if (r == BFS_OK) return PKG_OK;
    if (r == BFS_E_NOSPACE || r == BFS_E_FULL) return PKG_E_NOSPACE;
    return PKG_E_IO;
}

int repo_publish(void)
{
    size_t pl = (size_t)(_binary_hello_bpk_end - _binary_hello_bpk_start);
    size_t cl = (size_t)(_binary_catalog_txt_end - _binary_catalog_txt_start);

    if (pl == 0 || pl > BPK_MAX_FILE_BYTES || cl == 0 || cl > sizeof(g_pkg.catalog)) return PKG_E_FORMAT;
    if (bfs_write_file("hello.bpk", _binary_hello_bpk_start, (uint32_t)pl) != BFS_OK) return PKG_E_IO;
    if (bfs_write_file(CATALOG_FILE, _binary_catalog_txt_start, (uint32_t)cl) != BFS_OK) return PKG_E_IO;
    kputs("repo: published 2 files\n");
    return PKG_OK;
}

int pkg_install(const char *name)
{
    struct bpk_catalog_entry ce;
    struct bpk_pkg pkg;
    struct bfs_op ops[2 * BPK_MAX_FILES + 2];
    char pkgfile[BPK_NAME_FIELD];
    char old_files[BPK_MAX_FILES][BPK_NAME_FIELD];
    char p[BPK_NAME_FIELD];
    char v[BPK_NAME_FIELD];
    char f[BPK_NAME_FIELD];
    uint8_t digest[32];
    size_t nold = 0;
    size_t nops = 0;
    size_t reg_new = 0;
    size_t pos = 0;
    size_t i;
    int same_version = 0;
    int was_installed = 0;
    char installed_ver[BPK_NAME_FIELD];
    enum sec_decision decision;
    int cat_len;
    int size;
    int reg_len;
    int r;

    if (!bpk_name_ok(name) || bpk_package_file(name, pkgfile) != 0) return PKG_E_ARG;

    cat_len = read_file(CATALOG_FILE, g_pkg.catalog, sizeof(g_pkg.catalog));
    if (cat_len < 0) return PKG_E_NOTFOUND;
    if (bpk_catalog_find(g_pkg.catalog, (size_t)cat_len, name, &ce) != 0) return PKG_E_NOTFOUND;

    size = read_file(pkgfile, g_pkg.file, sizeof(g_pkg.file));
    if (size < 0) return PKG_E_NOTFOUND;

    /* Transport check: the whole file must match the catalogue's digest and size. */
    sha256(g_pkg.file, (size_t)size, digest);
    if ((uint32_t)size != ce.size || !digest_equal(digest, ce.digest)) {
        kputs("pkg: verify failed (catalogue digest): ");
        kputs(name);
        kputs("\n");
        return PKG_E_VERIFY;
    }
    /* Content check: the package's own structure and payload digest, and its name and version. */
    if (bpk_parse(g_pkg.file, (size_t)size, &pkg) != BPK_OK ||
        !str_eq(pkg.name, name) || !str_eq(pkg.version, ce.version)) {
        kputs("pkg: verify failed (package content): ");
        kputs(name);
        kputs("\n");
        return PKG_E_VERIFY;
    }

    reg_len = read_file(REGISTRY_FILE, g_pkg.registry, sizeof(g_pkg.registry));
    if (reg_len == -2) return PKG_E_IO;
    if (reg_len < 0) reg_len = 0;

    /* Which files does this package own now, and is it already installed at this version? */
    while ((r = bpk_registry_next(g_pkg.registry, (size_t)reg_len, &pos, p, v, f)) == 1) {
        if (str_eq(p, name)) {
            if (!was_installed) {
                str_copy(installed_ver, v);
                was_installed = 1;
            }
            if (str_eq(v, ce.version)) same_version = 1;
            if (nold < BPK_MAX_FILES) str_copy(old_files[nold], f);
            nold++;
        }
    }
    if (r < 0 || nold > BPK_MAX_FILES) return PKG_E_FORMAT;
    if (same_version && nold == pkg.count) {
        kputs("pkg: already installed ");
        kputs(name);
        kputs(" ");
        kputs(ce.version);
        kputs("\n");
        return PKG_OK;
    }

    /* Policy (ADR 0016): the subject needs the install grant, and the trust rule applies. */
    if (g_pkg.policy == NULL || g_pkg.subject == NULL) {
        decision = SEC_DENY_PERMISSION;
    } else {
        decision = sec_install_decision(g_pkg.policy, g_pkg.subject, was_installed ? installed_ver : NULL,
                                        ce.version, 1, 0);
    }
    if (decision != SEC_ALLOW) {
        (void)sec_audit_record(g_pkg.subject != NULL ? g_pkg.subject : "unknown", "install",
                               sec_decision_name(decision), name);
        kputs("security: install denied (");
        kputs(sec_decision_name(decision));
        kputs("): ");
        kputs(name);
        kputs("\n");
        return PKG_E_PERMISSION;
    }
    (void)sec_audit_record(g_pkg.subject, "install", "allow", name);

    /* A new file may not replace a file that another package or the user owns. */
    for (i = 0; i < pkg.count; i++) {
        if (str_eq(pkg.files[i].name, REGISTRY_FILE)) return PKG_E_CONFLICT;
        if (bfs_exists(pkg.files[i].name) && !in_list(old_files, nold, pkg.files[i].name)) {
            return PKG_E_CONFLICT;
        }
    }

    /* Transaction: remove files the new version no longer has, write the new files, rewrite the registry. */
    for (i = 0; i < nold; i++) {
        size_t k;
        int kept = 0;

        for (k = 0; k < pkg.count; k++) {
            if (str_eq(pkg.files[k].name, old_files[i])) kept = 1;
        }
        if (!kept) {
            ops[nops].name = old_files[i];
            ops[nops].data = NULL;
            ops[nops].len = 0;
            ops[nops].remove = 1;
            nops++;
        }
    }
    for (i = 0; i < pkg.count; i++) {
        ops[nops].name = pkg.files[i].name;
        ops[nops].data = pkg.files[i].data;
        ops[nops].len = pkg.files[i].size;
        ops[nops].remove = 0;
        nops++;
    }

    pos = 0;
    while ((r = bpk_registry_next(g_pkg.registry, (size_t)reg_len, &pos, p, v, f)) == 1) {
        size_t m;

        if (str_eq(p, name)) continue;
        m = bpk_registry_line(p, v, f, g_pkg.registry_new + reg_new, sizeof(g_pkg.registry_new) - reg_new);
        if (m == 0) return PKG_E_NOSPACE;
        reg_new += m;
    }
    for (i = 0; i < pkg.count; i++) {
        size_t m = bpk_registry_line(name, ce.version, pkg.files[i].name,
                                     g_pkg.registry_new + reg_new, sizeof(g_pkg.registry_new) - reg_new);
        if (m == 0) return PKG_E_NOSPACE;
        reg_new += m;
    }
    ops[nops].name = REGISTRY_FILE;
    ops[nops].data = (const uint8_t *)g_pkg.registry_new;
    ops[nops].len = (uint32_t)reg_new;
    ops[nops].remove = 0;
    nops++;

    r = map_txn_error(bfs_txn_commit(ops, nops));
    if (r != PKG_OK) return r;
    kputs("pkg: installed ");
    kputs(name);
    kputs(" ");
    kputs(ce.version);
    kputs(" (");
    kput_dec(pkg.count);
    kputs(" files)\n");
    return PKG_OK;
}

int pkg_remove(const char *name)
{
    struct bfs_op ops[BPK_MAX_FILES + 1];
    char old_files[BPK_MAX_FILES][BPK_NAME_FIELD];
    char ver[BPK_NAME_FIELD];
    char p[BPK_NAME_FIELD];
    char v[BPK_NAME_FIELD];
    char f[BPK_NAME_FIELD];
    size_t nold = 0;
    size_t nops = 0;
    size_t reg_new = 0;
    size_t pos = 0;
    size_t i;
    int reg_len;
    int r;
    if (g_pkg.policy == NULL || g_pkg.subject == NULL ||
        !sec_allowed(g_pkg.policy, g_pkg.subject, SEC_OP_PKG_INSTALL)) {
        (void)sec_audit_record(g_pkg.subject != NULL ? g_pkg.subject : "unknown", "remove",
                               "deny-permission", name);
        return PKG_E_PERMISSION;
    }
    (void)sec_audit_record(g_pkg.subject, "remove", "allow", name);

    if (!bpk_name_ok(name)) return PKG_E_ARG;
    reg_len = read_file(REGISTRY_FILE, g_pkg.registry, sizeof(g_pkg.registry));
    if (reg_len == -2) return PKG_E_IO;
    if (reg_len < 0) return PKG_E_NOTINSTALLED;

    while ((r = bpk_registry_next(g_pkg.registry, (size_t)reg_len, &pos, p, v, f)) == 1) {
        if (str_eq(p, name)) {
            if (nold == 0) str_copy(ver, v);
            if (nold < BPK_MAX_FILES) str_copy(old_files[nold], f);
            nold++;
        } else {
            size_t m = bpk_registry_line(p, v, f, g_pkg.registry_new + reg_new,
                                         sizeof(g_pkg.registry_new) - reg_new);
            if (m == 0) return PKG_E_NOSPACE;
            reg_new += m;
        }
    }
    if (r < 0 || nold > BPK_MAX_FILES) return PKG_E_FORMAT;
    if (nold == 0) return PKG_E_NOTINSTALLED;

    for (i = 0; i < nold; i++) {
        ops[nops].name = old_files[i];
        ops[nops].data = NULL;
        ops[nops].len = 0;
        ops[nops].remove = 1;
        nops++;
    }
    if (reg_new == 0) {
        ops[nops].name = REGISTRY_FILE;
        ops[nops].data = NULL;
        ops[nops].len = 0;
        ops[nops].remove = 1;
    } else {
        ops[nops].name = REGISTRY_FILE;
        ops[nops].data = (const uint8_t *)g_pkg.registry_new;
        ops[nops].len = (uint32_t)reg_new;
        ops[nops].remove = 0;
    }
    nops++;

    r = map_txn_error(bfs_txn_commit(ops, nops));
    if (r != PKG_OK) return r;
    kputs("pkg: removed ");
    kputs(name);
    kputs(" ");
    kputs(ver);
    kputs(" (");
    kput_dec(nold);
    kputs(" files)\n");
    return PKG_OK;
}

int pkg_selftest(void)
{
    int size;
    int r;

    /* Corrupt one payload byte of the published package, then install must refuse it. */
    size = read_file("hello.bpk", g_pkg.file, sizeof(g_pkg.file));
    if (size <= 0) return -1;
    g_pkg.file[size - 1] ^= 0x01;
    if (bfs_write_file("hello.bpk", g_pkg.file, (uint32_t)size) != BFS_OK) return -1;

    r = pkg_install("hello");
    if (r != PKG_E_VERIFY || bfs_exists("hello")) {
        kputs("pkg: FAIL (tampered package was not rejected)\n");
        return -1;
    }
    kputs("pkg: tampered repository file rejected: PASS\n");

    /* Republish the clean copies so the next install succeeds. */
    return repo_publish() == PKG_OK ? 0 : -1;
}
