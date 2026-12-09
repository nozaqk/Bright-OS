/*
 * bpk: host tool for the Bright repository (ADR 0011). Builds BRX1 images, BPK1
 * packages and the catalogue. It uses the same pure modules as the kernel, so the
 * kernel verifies exactly what this tool writes.
 *
 *   bpk brx IN OUT                      wrap a flat image as a BRX1 executable (entry 0)
 *   bpk pack NAME VERSION OUT FILE=PATH...   build a package
 *   bpk index OUT PACKAGE...            write catalogue lines for verified packages
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "kernel/bpk_core.h"
#include "kernel/exec_core.h"
#include "kernel/sha256.h"

static int read_file(const char *path, uint8_t **out, size_t *len)
{
    FILE *f = fopen(path, "rb");
    long n;

    if (f == NULL) return -1;
    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return -1;
    }
    if ((size_t)n > BPK_MAX_FILE_BYTES) {
        fclose(f);
        return -1;
    }
    *out = malloc(n > 0 ? (size_t)n : 1);
    if (*out == NULL) {
        fclose(f);
        return -1;
    }
    if (n > 0 && fread(*out, 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        free(*out);
        return -1;
    }
    fclose(f);
    *len = (size_t)n;
    return 0;
}

static int write_file(const char *path, const uint8_t *data, size_t len)
{
    FILE *f = fopen(path, "wb");

    if (f == NULL) return -1;
    if (len > 0 && fwrite(data, 1, len, f) != len) {
        fclose(f);
        return -1;
    }
    return fclose(f) == 0 ? 0 : -1;
}

static int cmd_brx(int argc, char **argv)
{
    uint8_t *img;
    uint8_t *out;
    size_t len;
    size_t total;

    if (argc != 4) return 2;
    if (read_file(argv[2], &img, &len) != 0 || len == 0 || len > BRX_IMAGE_MAX) {
        fprintf(stderr, "bpk: cannot read image %s\n", argv[2]);
        return 1;
    }
    out = malloc(BRX_HEADER_BYTES + len);
    total = brx_build(out, BRX_HEADER_BYTES + len, img, len, 0);
    if (total == 0 || write_file(argv[3], out, total) != 0) {
        fprintf(stderr, "bpk: cannot write %s\n", argv[3]);
        return 1;
    }
    free(out);
    free(img);
    return 0;
}

static int cmd_pack(int argc, char **argv)
{
    struct bpk_file files[BPK_MAX_FILES];
    uint8_t *datas[BPK_MAX_FILES];
    uint8_t *out;
    size_t n;
    int count = argc - 5;
    int i;
    size_t total;

    if (argc < 6 || count > (int)BPK_MAX_FILES) return 2;
    if (!bpk_name_ok(argv[2]) || !bpk_name_ok(argv[3])) {
        fprintf(stderr, "bpk: invalid package name or version\n");
        return 1;
    }
    for (i = 0; i < count; i++) {
        const char *eq = strchr(argv[5 + i], '=');
        size_t nl;
        size_t dl;

        if (eq == NULL || eq == argv[5 + i]) return 2;
        nl = (size_t)(eq - argv[5 + i]);
        if (nl >= BPK_NAME_FIELD) {
            fprintf(stderr, "bpk: file name too long\n");
            return 1;
        }
        memset(files[i].name, 0, BPK_NAME_FIELD);
        memcpy(files[i].name, argv[5 + i], nl);
        if (read_file(eq + 1, &datas[i], &dl) != 0) {
            fprintf(stderr, "bpk: cannot read %s\n", eq + 1);
            return 1;
        }
        files[i].data = datas[i];
        files[i].size = (uint32_t)dl;
    }
    out = malloc(BPK_MAX_FILE_BYTES);
    total = bpk_build(out, BPK_MAX_FILE_BYTES, argv[2], argv[3], files, (uint32_t)count);
    if (total == 0 || write_file(argv[4], out, total) != 0) {
        fprintf(stderr, "bpk: packing failed (payload over %u bytes?)\n", (unsigned)BPK_MAX_PAYLOAD);
        return 1;
    }
    n = total;
    printf("bpk: packed %s %s (%u files, %lu bytes)\n", argv[2], argv[3], (unsigned)count, (unsigned long)n);
    free(out);
    for (i = 0; i < count; i++) free(datas[i]);
    return 0;
}

static int cmd_index(int argc, char **argv)
{
    FILE *o;
    int i;

    if (argc < 4) return 2;
    o = fopen(argv[2], "w");
    if (o == NULL) return 1;
    for (i = 3; i < argc; i++) {
        uint8_t *file;
        size_t len;
        struct bpk_pkg pkg;
        uint8_t digest[32];
        char line[256];
        size_t n;

        if (read_file(argv[i], &file, &len) != 0 || bpk_parse(file, len, &pkg) != BPK_OK) {
            fprintf(stderr, "bpk: %s is not a valid package\n", argv[i]);
            fclose(o);
            return 1;
        }
        sha256(file, len, digest);
        n = bpk_catalog_line(pkg.name, pkg.version, digest, (uint32_t)len, line, sizeof(line));
        if (n == 0 || fwrite(line, 1, n, o) != n) {
            fclose(o);
            return 1;
        }
        free(file);
    }
    return fclose(o) == 0 ? 0 : 1;
}

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    if (strcmp(argv[1], "brx") == 0) return cmd_brx(argc, argv);
    if (strcmp(argv[1], "pack") == 0) return cmd_pack(argc, argv);
    if (strcmp(argv[1], "index") == 0) return cmd_index(argc, argv);
    return 2;
}
