/*
 * Installer and recovery on the volume (ADR 0017). See install.h.
 */

#include "install.h"
#include "../common/version.h"
#include "apps_core.h"
#include "bpk_core.h"
#include "fs.h"
#include "fs_core.h"
#include "kprint.h"
#include "security_core.h"
#include "sha256.h"

#define SYSTEM_FILE "system"

/* Non-zero magic keeps this object in .data (the kernel must not use .bss). */
static struct {
    uint64_t magic;
    char text[256];
    uint8_t package[BPK_MAX_FILE_BYTES];
    char catalog[1024];
} g_install = { .magic = 0x494E535400000001ULL };

static int save(const struct sys_record *r)
{
    size_t n = sys_record_serialize(r, g_install.text, sizeof g_install.text);

    if (n == 0 || bfs_write_file(SYSTEM_FILE, (const uint8_t *)g_install.text, (uint32_t)n) != BFS_OK) {
        kputs("installer: could not store the system record\n");
        return -1;
    }
    return 0;
}

/* Writes the release as "MAJOR.MINOR.PATCH" into out (at least 16 bytes). */
static void release_string(char *out, uint32_t patch_offset)
{
    char num[12];
    uint32_t parts[3];
    size_t at = 0;
    int p;

    parts[0] = BRIGHT_OS_VERSION_MAJOR;
    parts[1] = BRIGHT_OS_VERSION_MINOR;
    parts[2] = BRIGHT_OS_VERSION_PATCH + patch_offset;
    for (p = 0; p < 3; p++) {
        size_t k;
        fmt_dec(parts[p], num, sizeof num);
        if (p > 0 && at + 1 < 16) out[at++] = '.';
        for (k = 0; num[k] != '\0' && at + 1 < 16; k++) out[at++] = num[k];
    }
    out[at] = '\0';
}

static void say_release(const char *prefix, const char *version)
{
    kputs(prefix);
    kputs(version);
    kputs("\n");
}

enum sys_action install_boot(struct sys_record *r)
{
    int n = bfs_read_file(SYSTEM_FILE, (uint8_t *)g_install.text, sizeof g_install.text);
    int present = n >= 0;
    int valid = present && sys_record_parse(r, g_install.text, (size_t)n) == 0;
    char release[16];
    char candidate[16];
    enum sys_action act;

    release_string(release, 0);
    act = sys_plan_boot(r, present, valid);

    switch (act) {
    case SYS_ACT_INSTALL:
        sys_record_fresh(r, release);
        if (save(r) != 0) return SYS_ACT_RECOVERY;
        say_release("installer: fresh volume, installed ", release);
        /* First boot follows in the same boot. */
        r->state = SYS_STATE_READY;
        if (save(r) != 0) return SYS_ACT_RECOVERY;
        kputs("first boot: setup complete\n");
        break;
    case SYS_ACT_FIRST_BOOT:
        r->state = SYS_STATE_READY;
        if (save(r) != 0) return SYS_ACT_RECOVERY;
        kputs("first boot: setup complete\n");
        break;
    case SYS_ACT_READY:
        say_release("system: ready ", r->version);
        break;
    case SYS_ACT_TRIAL: {
        uint32_t count = sys_trial(r);
        if (save(r) != 0) return SYS_ACT_RECOVERY;
        say_release("update: trial boot ", r->candidate);
        kputs("update: attempt ");
        kput_dec(count);
        kputs(" of ");
        kput_dec(SYS_TRIALS_MAX);
        kputs("\n");
        break;
    }
    case SYS_ACT_ROLLBACK:
        fmt_copy(candidate, sizeof candidate, r->candidate);
        if (sys_rollback(r) != 0 || save(r) != 0) return SYS_ACT_RECOVERY;
        kputs("recovery: staged ");
        kputs(candidate);
        kputs(" failed its trial boots, rolled back to ");
        kputs(r->version);
        kputs("\n");
        break;
    case SYS_ACT_RECOVERY:
        kputs("recovery: system record unreadable, volume left unchanged\n");
        break;
    }
    return act;
}

static int strcmp_local(const char *a, const char *b)
{
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return (unsigned char)*a - (unsigned char)*b;
}

/* True if the staged payload (hello.bpk) matches its catalogue digest. */
static int payload_verified(void)
{
    struct bpk_catalog_entry ce;
    int cat_len = bfs_read_file("catalog", (uint8_t *)g_install.catalog, sizeof g_install.catalog);
    int size = bfs_read_file("hello.bpk", g_install.package, sizeof g_install.package);
    uint8_t digest[32];
    int i;

    if (cat_len <= 0 || size <= 0) return 0;
    if (bpk_catalog_find(g_install.catalog, (size_t)cat_len, "hello", &ce) != 0) return 0;
    if ((uint32_t)size != ce.size) return 0;
    sha256(g_install.package, (size_t)size, digest);
    for (i = 0; i < 32; i++) {
        if (digest[i] != ce.digest[i]) return 0;
    }
    return 1;
}

int install_update_trial_demo(struct sys_record *r)
{
    char candidate[16];
    char release[16];
    int i;
    int ok;

    if (r->state != SYS_STATE_READY) return -1;
    release_string(release, 0);
    release_string(candidate, 1);
    ok = payload_verified();
    if (sys_stage(r, candidate, ok) != 0) {
        kputs("update: candidate refused (payload digest or version)\n");
        return -1;
    }
    if (save(r) != 0) return -1;
    kputs("update: staged ");
    kputs(candidate);
    kputs(" (payload hello.bpk matches its catalogue digest, simulated release)\n");

    /* Trial boots: one per attempt, then the attempt that rolls back, then normal. */
    for (i = 0; i <= SYS_TRIALS_MAX + 1; i++) {
        enum sys_action act = install_boot(r);
        if (act == SYS_ACT_RECOVERY) return -1;
        if (act == SYS_ACT_ROLLBACK) {
            if (r->state != SYS_STATE_READY || strcmp_local(r->version, release) != 0) return -1;
            kputs("update: rollback restored ");
            kputs(release);
            kputs(" PASS\n");
            return 0;
        }
    }
    return -1;
}
