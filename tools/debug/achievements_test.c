// Synthetic unit test for AoEr's 44 Steam-parity achievement events over a real RL_SESSION socket.
#include "achievements.h"
#include "host.h"
#include "platform/platform.h"

#include <ctype.h>
#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

// Minimal host/platform stubs so achievements.c compiles standalone.
const char rt_port_version[] = "1.0.1";
static RtConfig g_cfg = {.profile = "."};
const RtConfig *rt_config(void) { return &g_cfg; }
void rt_log(const char *fmt, ...) { (void)fmt; }
int plat_mem_readable(uint64_t addr, size_t n) { (void)addr; (void)n; return 1; }
uint64_t hostfn_address(GuestFn fn) { (void)fn; return 0; }
int plat_file_exists(const char *p) { struct stat st; return stat(p, &st) == 0; }
int64_t plat_file_size(const char *p) { struct stat st; return stat(p, &st) == 0 ? st.st_size : -1; }
void plat_file_mkdir_p(const char *p) { (void)mkdir(p, 0755); }
uint8_t *plat_file_read(const char *p, uint64_t *size) {
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc((size_t)n + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)n, f);
    buf[got] = 0;
    fclose(f);
    if (size) *size = got;
    return buf;
}
int plat_file_write_atomic(const char *p, const void *data, size_t n) {
    FILE *f = fopen(p, "wb");
    if (!f) return 0;
    int ok = fwrite(data, 1, n, f) == n;
    fclose(f);
    return ok;
}
uint64_t plat_unix_time_ns(void) { return (uint64_t)time(NULL) * 1000000000ULL; }
int plat_gmtime(int64_t sec, struct tm *out) { time_t t = (time_t)sec; return gmtime_r(&t, out) != NULL; }
void plat_mutex_lock(PlatMutex *m) { (void)m; }
void plat_mutex_unlock(PlatMutex *m) { (void)m; }

#include "achievements.c"

static void fire_upper(const char *lower, float progress) {
    uint16_t u16[128];
    int32_t i = 0;
    for (; lower[i] && i < 126; ++i) u16[i] = (uint16_t)toupper((unsigned char)lower[i]);
    u16[i] = 0;
    int got = achievements_unlock_utf16(u16, i + 1, progress);
    if (progress >= 0.9999f && !got) {
        fprintf(stderr, "FAIL: %s did not unlock\n", lower);
        exit(1);
    }
    if (progress < 0.9999f && got) {
        fprintf(stderr, "FAIL: %s unlocked at progress=%f\n", lower, progress);
        exit(1);
    }
}

int main(int argc, char **argv) {
    achievements_start();
    achievements_save_loaded();
    if (argc > 1 && !strcmp(argv[1], "partial")) {
        // Partial progress must not unlock; full progress unlocks first 2 events.
        fire_upper("ach_quest_cleared_1", 0.5f);
        fire_upper("ach_quest_cleared_1", 1.0f);
        fire_upper("ach_event_scene_1", 1.0f);
    } else if (argc > 1 && !strcmp(argv[1], "all")) {
        // Unlock all 43 non-platinum events; ach_all_achieved must auto-fire last.
        for (int i = 0; i < COUNT; ++i) {
            if (i == ACH_ach_all_achieved) continue;
            fire_upper(names[i], 1.0f);
        }
    }
    achievements_present();
    achievements_stop();
    return 0;
}
