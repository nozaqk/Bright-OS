#include "service.h"

#include "kprint.h"
#include "user.h"

/* Built-in service programs, embedded as blobs by the Makefile (the user/ directory). */
extern const uint8_t _binary_logger_bin_start[];
extern const uint8_t _binary_logger_bin_end[];
extern const uint8_t _binary_client_bin_start[];
extern const uint8_t _binary_client_bin_end[];
extern const uint8_t _binary_flaky_bin_start[];
extern const uint8_t _binary_flaky_bin_end[];

struct service {
    const char *name;
    const uint8_t *begin;
    const uint8_t *end;
    int handles[USER_HANDLES];
    unsigned max_restarts;
    unsigned restarts;
    uint32_t status;
    size_t thread;
    uint64_t last_status;
};

/* Static table. Names and program pointers are non-zero, so the table stays out of .bss. */
static struct service g_services[] = {
    { "logger", _binary_logger_bin_start, _binary_logger_bin_end, { 0, -1 }, 1, 0, 0, 0, 0 },
    { "client", _binary_client_bin_start, _binary_client_bin_end, { 0, -1 }, 0, 0, 0, 0, 0 },
    { "flaky",  _binary_flaky_bin_start,  _binary_flaky_bin_end,  { -1, -1 }, 2, 0, 0, 0, 0 },
};

#define SERVICE_COUNT ((int)(sizeof(g_services) / sizeof(g_services[0])))

static void start_process(int idx)
{
    struct service *s = &g_services[idx];

    s->status = SVC_STATUS_RUNNING;
    s->thread = user_spawn_ex(s->begin, (size_t)(s->end - s->begin), s->handles, idx);
}

void service_start_all(void)
{
    int i;

    for (i = 0; i < SERVICE_COUNT; i++) {
        { uint64_t log_flags = kprint_lock();
        kputs("service: started ");
        kputs(g_services[i].name);
        kputs("\n");
        kprint_unlock(log_flags); }
        start_process(i);
    }
}

void service_on_exit(int idx, uint64_t status)
{
    struct service *s;

    if (idx < 0 || idx >= SERVICE_COUNT) {
        kpanic("service: bad index on exit");
    }
    s = &g_services[idx];
    s->last_status = status;

    { uint64_t log_flags = kprint_lock();
    kputs("service: ");
    kputs(s->name);
    kputs(" exited with status ");
    kput_dec(status);
    kputs("\n");
    kprint_unlock(log_flags); }

    if (status == 0) {
        s->status = SVC_STATUS_DONE;
        return;
    }
    if (s->restarts < s->max_restarts) {
        s->restarts++;
        { uint64_t log_flags = kprint_lock();
        kputs("service: restarting ");
        kputs(s->name);
        kputs(" (restart ");
        kput_dec(s->restarts);
        kputs(" of ");
        kput_dec(s->max_restarts);
        kputs(")\n");
        kprint_unlock(log_flags); }
        start_process(idx);
        return;
    }
    s->status = SVC_STATUS_FAILED;
    { uint64_t log_flags = kprint_lock();
    kputs("service: ");
    kputs(s->name);
    kputs(" failed: restart limit (");
    kput_dec(s->max_restarts);
    kputs(") reached\n");
    kprint_unlock(log_flags); }
}

uint32_t service_status(int idx)
{
    return g_services[idx].status;
}

unsigned service_restarts(int idx)
{
    return g_services[idx].restarts;
}
