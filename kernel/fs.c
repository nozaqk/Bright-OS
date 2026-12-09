#include "fs.h"

#include "block.h"
#include "fs_core.h"
#include "kprint.h"

/* Non-zero magic keeps this object in .data (the kernel must not use .bss). */
static struct {
    uint64_t magic;
    int mounted;
    uint64_t slot;               /* superblock slot the current state was read from */
    struct bfs_super cur;
} g_fs = { .magic = 0x4653000000000001ULL };

static int read_super(uint64_t sector, struct bfs_super *s)
{
    uint8_t buf[BFS_SECTOR_SIZE];

    if (block_read(sector, buf) != 0) return -1;
    return bfs_super_decode(buf, block_capacity(), s) == BFS_OK ? 0 : -1;
}

static int write_data(uint64_t start, const uint8_t *data, uint32_t len)
{
    uint8_t sec[BFS_SECTOR_SIZE];
    uint64_t i;
    uint64_t n = bfs_sectors_for(len);

    for (i = 0; i < n; i++) {
        uint32_t off = (uint32_t)(i * BFS_SECTOR_SIZE);
        uint32_t chunk = len - off;
        uint32_t k;

        if (chunk > BFS_SECTOR_SIZE) chunk = BFS_SECTOR_SIZE;
        for (k = 0; k < BFS_SECTOR_SIZE; k++) {
            sec[k] = k < chunk ? data[off + k] : 0;
        }
        if (block_write(start + i, sec) != 0) return -1;
    }
    return 0;
}

static int place(const char *name, uint32_t len, uint64_t *start)
{
    struct bfs_extent used[BFS_MAX_FILES];
    size_t nused;

    (void)name;
    nused = bfs_used_extents(&g_fs.cur, used, BFS_MAX_FILES);
    return bfs_find_run(used, nused, g_fs.cur.total_sectors, bfs_sectors_for(len), start);
}

int bfs_mount(void)
{
    struct bfs_super a;
    struct bfs_super b;
    int ra;
    int rb;

    ra = read_super(0, &a);
    rb = read_super(1, &b);
    g_fs.mounted = 0;
    if (ra == 0 && (rb != 0 || a.generation > b.generation)) {
        g_fs.cur = a;
        g_fs.slot = 0;
    } else if (rb == 0) {
        g_fs.cur = b;
        g_fs.slot = 1;
    } else {
        return -1;
    }
    g_fs.mounted = 1;
    return 0;
}

int bfs_format(void)
{
    struct bfs_super s;
    uint8_t buf[BFS_SECTOR_SIZE];
    uint64_t cap = block_capacity();
    uint32_t i;

    if (cap < BFS_DATA_START) return -1;
    if (bfs_mount() == 0) return -1;      /* never overwrite a valid volume */

    s.generation = 1;
    s.total_sectors = cap;
    s.count = 0;
    for (i = 0; i < BFS_MAX_FILES; i++) {
        s.files[i].name[0] = 0;
        s.files[i].size = 0;
        s.files[i].start = 0;
    }
    bfs_super_encode(&s, buf);
    if (block_write(1, buf) != 0) return -1;   /* generation 1 belongs in slot 1 */
    return bfs_mount();
}

int bfs_write_file(const char *name, const uint8_t *data, uint32_t len)
{
    struct bfs_super next;
    uint8_t buf[BFS_SECTOR_SIZE];
    uint64_t start;
    int idx;
    size_t k;

    if (!g_fs.mounted || !bfs_name_valid(name) || data == NULL || len == 0) return BFS_E_ARG;
    if (place(name, len, &start) != BFS_OK) return BFS_E_NOSPACE;
    if (write_data(start, data, len) != 0) return BFS_E_IO;

    next = g_fs.cur;
    idx = bfs_find(&next, name);
    if (idx < 0) {
        if (next.count >= BFS_MAX_FILES) return BFS_E_FULL;
        idx = (int)next.count;
        next.count++;
    }
    for (k = 0; k < BFS_NAME_FIELD; k++) {   /* name is validated: NUL-terminated within 16 bytes */
        next.files[idx].name[k] = name[k];
        if (name[k] == 0) break;
    }
    next.files[idx].size = len;
    next.files[idx].start = (uint32_t)start;
    next.generation = g_fs.cur.generation + 1;

    /* Commit point: the new superblock goes to the slot the new generation maps to. */
    bfs_super_encode(&next, buf);
    if (block_write(next.generation % 2, buf) != 0) return BFS_E_IO;
    g_fs.cur = next;
    g_fs.slot = next.generation % 2;
    return BFS_OK;
}

int bfs_write_uncommitted(const char *name, const uint8_t *data, uint32_t len)
{
    uint64_t start;

    if (!g_fs.mounted || !bfs_name_valid(name) || data == NULL || len == 0) return BFS_E_ARG;
    if (place(name, len, &start) != BFS_OK) return BFS_E_NOSPACE;
    return write_data(start, data, len) == 0 ? BFS_OK : BFS_E_IO;
}

int bfs_read_file(const char *name, uint8_t *buf, uint32_t cap)
{
    uint8_t sec[BFS_SECTOR_SIZE];
    uint64_t i;
    uint64_t n;
    int idx;
    uint32_t size;

    if (!g_fs.mounted || buf == NULL) return BFS_E_ARG;
    idx = bfs_find(&g_fs.cur, name);
    if (idx < 0) return BFS_E_NOTFOUND;
    size = g_fs.cur.files[idx].size;
    if (size > cap) return BFS_E_ARG;

    n = bfs_sectors_for(size);
    for (i = 0; i < n; i++) {
        uint32_t off = (uint32_t)(i * BFS_SECTOR_SIZE);
        uint32_t chunk = size - off;
        uint32_t k;

        if (block_read(g_fs.cur.files[idx].start + i, sec) != 0) return BFS_E_IO;
        if (chunk > BFS_SECTOR_SIZE) chunk = BFS_SECTOR_SIZE;
        for (k = 0; k < chunk; k++) {
            buf[off + k] = sec[k];
        }
    }
    return (int)size;
}

int bfs_exists(const char *name)
{
    return g_fs.mounted && bfs_find(&g_fs.cur, name) >= 0;
}

int bfs_file_size(const char *name)
{
    int idx;

    if (!g_fs.mounted) return BFS_E_ARG;
    idx = bfs_find(&g_fs.cur, name);
    if (idx < 0) return BFS_E_NOTFOUND;
    return (int)g_fs.cur.files[idx].size;
}

int bfs_read_at(const char *name, uint32_t offset, uint8_t *buf, uint32_t len)
{
    uint8_t sec[BFS_SECTOR_SIZE];
    uint32_t size;
    uint32_t n;
    uint32_t done = 0;
    int idx;

    if (!g_fs.mounted || buf == NULL) return BFS_E_ARG;
    idx = bfs_find(&g_fs.cur, name);
    if (idx < 0) return BFS_E_NOTFOUND;
    size = g_fs.cur.files[idx].size;
    if (offset >= size) return 0;
    n = size - offset;
    if (n > len) n = len;

    while (done < n) {
        uint32_t pos = offset + done;
        uint32_t inoff = pos % BFS_SECTOR_SIZE;
        uint32_t chunk = BFS_SECTOR_SIZE - inoff;
        uint32_t k;

        if (chunk > n - done) chunk = n - done;
        if (block_read(g_fs.cur.files[idx].start + pos / BFS_SECTOR_SIZE, sec) != 0) return BFS_E_IO;
        for (k = 0; k < chunk; k++) {
            buf[done + k] = sec[inoff + k];
        }
        done += chunk;
    }
    return (int)n;
}

int bfs_list_entry(uint32_t index, char *name, uint32_t *size)
{
    uint32_t k;

    if (!g_fs.mounted || name == NULL || size == NULL || index >= g_fs.cur.count) return 0;
    for (k = 0; k < BFS_NAME_FIELD; k++) {
        name[k] = g_fs.cur.files[index].name[k];
    }
    *size = g_fs.cur.files[index].size;
    return 1;
}

uint64_t bfs_generation(void)
{
    return g_fs.cur.generation;
}

static int same_name(const char *a, const char *b)
{
    size_t i;

    for (i = 0; i < BFS_NAME_FIELD; i++) {
        if (a[i] != b[i]) return 0;
        if (a[i] == 0) return 1;
    }
    return 1;
}

int bfs_txn_commit(const struct bfs_op *ops, size_t n)
{
    struct bfs_super next;
    struct bfs_extent used[3 * BFS_MAX_FILES];
    uint64_t starts[2 * BFS_MAX_FILES];
    uint8_t buf[BFS_SECTOR_SIZE];
    size_t nused;
    size_t i;
    size_t k;

    if (!g_fs.mounted || ops == NULL || n == 0 || n > 2 * BFS_MAX_FILES) return BFS_E_ARG;
    for (i = 0; i < n; i++) {
        if (!bfs_name_valid(ops[i].name)) return BFS_E_ARG;
        for (k = 0; k < i; k++) {
            if (same_name(ops[k].name, ops[i].name)) return BFS_E_ARG;
        }
        if (ops[i].remove) {
            if (bfs_find(&g_fs.cur, ops[i].name) < 0) return BFS_E_NOTFOUND;
        } else if (ops[i].data == NULL || ops[i].len == 0) {
            return BFS_E_ARG;
        }
    }

    /* Place every new file in space free in the current state (old copies stay until commit). */
    nused = bfs_used_extents(&g_fs.cur, used, BFS_MAX_FILES);
    for (i = 0; i < n; i++) {
        uint64_t sectors;

        if (ops[i].remove) continue;
        sectors = bfs_sectors_for(ops[i].len);
        if (bfs_find_run(used, nused, g_fs.cur.total_sectors, sectors, &starts[i]) != BFS_OK) {
            return BFS_E_NOSPACE;
        }
        used[nused].start = starts[i];
        used[nused].end = starts[i] + sectors;
        nused++;
    }
    for (i = 0; i < n; i++) {
        if (!ops[i].remove && write_data(starts[i], ops[i].data, ops[i].len) != 0) return BFS_E_IO;
    }

    /* Apply removals, then replacements and additions, to a copy of the directory. */
    next = g_fs.cur;
    for (i = 0; i < n; i++) {
        int idx;

        if (!ops[i].remove) continue;
        idx = bfs_find(&next, ops[i].name);
        for (k = (size_t)idx; k + 1 < next.count; k++) {
            next.files[k] = next.files[k + 1];
        }
        next.count--;
    }
    for (i = 0; i < n; i++) {
        int idx;

        if (ops[i].remove) continue;
        idx = bfs_find(&next, ops[i].name);
        if (idx < 0) {
            if (next.count >= BFS_MAX_FILES) return BFS_E_FULL;
            idx = (int)next.count;
            next.count++;
        }
        for (k = 0; k < BFS_NAME_FIELD; k++) {
            next.files[idx].name[k] = ops[i].name[k];
            if (ops[i].name[k] == 0) break;
        }
        next.files[idx].size = ops[i].len;
        next.files[idx].start = (uint32_t)starts[i];
    }
    next.generation = g_fs.cur.generation + 1;

    bfs_super_encode(&next, buf);
    if (block_write(next.generation % 2, buf) != 0) return BFS_E_IO;
    g_fs.cur = next;
    g_fs.slot = next.generation % 2;
    return BFS_OK;
}

static int fail(const char *what)
{
    kputs("fs: FAIL (");
    kputs(what);
    kputs(")\n");
    return -1;
}

static uint32_t slen(const char *s)
{
    uint32_t n = 0;

    while (s[n] != 0) n++;
    return n;
}

static int same(const uint8_t *a, const uint8_t *b, uint32_t n)
{
    uint32_t i;

    for (i = 0; i < n; i++) {
        if (a[i] != b[i]) return 0;
    }
    return 1;
}

int bfs_selftest(void)
{
    static const char alpha[] = "alpha: committed state\n";
    static const char beta[] = "beta: never committed\n";
    static const char gamma[] = "gamma: committed then corrupted\n";
    uint8_t pat[700];
    uint8_t buf[700];
    uint8_t sec[BFS_SECTOR_SIZE];
    uint64_t ga;
    uint64_t gg;
    uint64_t slot;
    uint32_t i;

    if (!g_fs.mounted) return fail("not mounted");

    /* 1. A committed write. */
    if (bfs_write_file("alpha", (const uint8_t *)alpha, slen(alpha)) != BFS_OK) return fail("commit alpha");
    ga = bfs_generation();

    /* 2. Data written but never committed must be invisible after a remount. */
    if (bfs_write_uncommitted("beta", (const uint8_t *)beta, slen(beta)) != BFS_OK) return fail("uncommitted write");
    if (bfs_mount() != 0 || bfs_exists("beta") || !bfs_exists("alpha") || bfs_generation() != ga) {
        return fail("uncommitted visible");
    }
    kputs("fs: uncommitted write invisible after remount: PASS\n");

    /* 3. Commit a second file, then corrupt the superblock it was committed in. */
    if (bfs_write_file("gamma", (const uint8_t *)gamma, slen(gamma)) != BFS_OK) return fail("commit gamma");
    gg = bfs_generation();
    slot = gg % 2;
    if (block_read(slot, sec) != 0) return fail("read slot");
    sec[100] ^= 0xFF;
    if (block_write(slot, sec) != 0) return fail("corrupt slot");
    if (bfs_mount() != 0 || bfs_generation() != ga || bfs_exists("gamma")) return fail("recovery");
    kputs("fs: recovered generation ");
    kput_dec(ga);
    kputs(" after corrupt newest superblock: PASS\n");

    /* 4. A multi-sector file survives a remount intact. */
    for (i = 0; i < sizeof(pat); i++) {
        pat[i] = (uint8_t)(i * 7u + 3u);
    }
    if (bfs_write_file("delta", pat, sizeof(pat)) != BFS_OK) return fail("commit delta");
    if (bfs_mount() != 0 || bfs_read_file("delta", buf, sizeof(buf)) != (int)sizeof(buf) ||
        !same(buf, pat, sizeof(pat))) {
        return fail("round trip");
    }
    kputs("fs: round trip PASS (delta, 700 bytes, generation ");
    kput_dec(bfs_generation());
    kputs(")\n");
    return 0;
}
