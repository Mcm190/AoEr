// Recomp Achievements for The Adventures of Elliot (AoEr): bridges the game's own UE5 UAchievementSubsystem
// (FAchievementPlatformWrapper vtable at main+0x7629070) to RecompLauncher's rl_achievements channel, giving exact
// 44/44 parity with the Steam achievement list without duplicating game logic.
#include "achievements.h"
#include "cJSON.h"
#include "host.h"
#include "platform/platform.h"
#include "rl_achievements.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
#define EVENT(name) ACH_##name,
#include "achievement_events.inc"
#undef EVENT
    COUNT
} Event;

static const char *const names[] = {
#define EVENT(name) #name,
#include "achievement_events.inc"
#undef EVENT
};

// FAchievementPlatformWrapper vtable offsets in Elliot 1.1.0 main (build 31f9455b517fe836).
enum {
    VTABLE_OFF = 0x7629070,
    FN_AVAILABLE = 0x40275f8,
    FN_SHOULD_SEND = 0x4027620,
    FN_WRITE = 0x4027a18,
};

static PlatMutex lock = PLAT_MUTEX_INIT;
static char path[2200];
static cJSON *unlocked;
static int active, dirty, readonly;
static unsigned char earned[COUNT];

static void persist_locked(void) {
    if (!dirty || readonly || !unlocked) return;
    cJSON *root = cJSON_CreateObject();
    if (!root) return;
    cJSON_AddNumberToObject(root, "version", 1);
    cJSON_AddItemReferenceToObject(root, "unlocked", unlocked);
    char *text = cJSON_Print(root);
    cJSON_Delete(root);
    if (text && plat_file_write_atomic(path, text, strlen(text))) dirty = 0;
    else rt_log("achievements: cannot save %s", path);
    free(text);
}

static void award_locked(Event event, int earlier) {
    if (earned[event]) return;
    struct tm now;
    char stamp[32];
    if (!plat_gmtime((int64_t)(plat_unix_time_ns() / 1000000000), &now) ||
        !strftime(stamp, sizeof stamp, "%Y-%m-%dT%H:%M:%SZ", &now))
        return;
    if (!cJSON_AddStringToObject(unlocked, names[event], stamp)) return;
    earned[event] = dirty = 1;
    if (earlier) {
        rl_ach_event_earlier(names[event]);
    } else {
        rt_log("achievement: %s", names[event]);
        rl_ach_event(names[event]);
    }
}

static void check_all_achieved_locked(int earlier) {
    if (earned[ACH_ach_all_achieved]) return;
    for (int i = 0; i < COUNT; ++i)
        if (i != ACH_ach_all_achieved && !earned[i]) return;
    award_locked(ACH_ach_all_achieved, earlier);
}

static void restore_locked(void) {
    if (!plat_file_exists(path)) return;
    uint64_t size = 0;
    int64_t fsz = plat_file_size(path);
    uint8_t *data = fsz > 0 && fsz <= (1 << 20) ? plat_file_read(path, &size) : NULL;
    cJSON *root = data ? cJSON_ParseWithLengthOpts((char *)data, size + 1, NULL, 1) : NULL;
    free(data);
    const cJSON *ver = cJSON_GetObjectItemCaseSensitive(root, "version");
    const cJSON *obj = cJSON_GetObjectItemCaseSensitive(root, "unlocked");
    if (!cJSON_IsNumber(ver) || ver->valueint != 1 || !cJSON_IsObject(obj)) {
        rt_log("achievements: unrecognized %s, leaving it untouched", path);
        readonly = 1;
        cJSON_Delete(root);
        return;
    }
    cJSON_Delete(unlocked);
    unlocked = cJSON_DetachItemFromObjectCaseSensitive(root, "unlocked");
    cJSON_Delete(root);
    for (int i = 0; i < COUNT; ++i) {
        earned[i] = cJSON_IsString(cJSON_GetObjectItemCaseSensitive(unlocked, names[i]));
        if (earned[i] && i != ACH_ach_all_achieved) rl_ach_event_earlier(names[i]);
    }
    if (earned[ACH_ach_all_achieved]) rl_ach_event_earlier(names[ACH_ach_all_achieved]);
}

static int find_event(const char *ascii) {
    for (int i = 0; i < COUNT; ++i)
        if (!strcmp(names[i], ascii)) return i;
    return -1;
}

int achievements_unlock_utf16(const uint16_t *chars, int32_t len, float progress) {
    if (!chars || len <= 1 || progress < 0.9999f) return 0;
    char ascii[128];
    int n = 0;
    for (int32_t i = 0; i < len && chars[i] != 0 && n < (int)sizeof ascii - 1; ++i) {
        uint16_t ch = chars[i];
        if (ch >= 128) return 0;
        ascii[n++] = (char)tolower((unsigned char)ch);
    }
    ascii[n] = '\0';
    int ev = find_event(ascii);
    if (ev < 0) {
        rt_log("achievements: unknown game achievement '%s'", ascii);
        return 0;
    }
    plat_mutex_lock(&lock);
    if (active) {
        award_locked((Event)ev, 0);
        check_all_achieved_locked(0);
        persist_locked();
    }
    plat_mutex_unlock(&lock);
    return 1;
}

// ---- Guest vtable overrides for FAchievementPlatformWrapper (main+0x7629070)
// vtable+0x18 (0x40275f8): bool IsAvailable(this)
static void ov_ach_available(Cpu *c) { ret_x(c, 1); }

// vtable+0x20 (0x4027620): bool ShouldSend(this, const FString &id, float progress)
static void ov_ach_should_send(Cpu *c) { ret_x(c, 1); }

// vtable+0x28 (0x4027a18): bool WriteAchievement(this, const FString &id, float progress)
static void ov_ach_write(Cpu *c) {
    uint64_t fstr = arg_x(c, 1);
    float progress = arg_s(c, 0);
    if (!fstr || !plat_mem_readable(fstr, 16)) {
        ret_x(c, 0);
        return;
    }
    uint64_t ptr = LD64(fstr);
    int32_t len = (int32_t)LD32(fstr + 8);
    if (!ptr || len <= 1 || len > 128 || !plat_mem_readable(ptr, (size_t)len * 2)) {
        ret_x(c, 0);
        return;
    }
    int done = achievements_unlock_utf16((const uint16_t *)(uintptr_t)ptr, len, progress);
    ret_x(c, (uint64_t)done);
}

HOST_FUNCTION("aoer_ach_available", ov_ach_available);
HOST_FUNCTION("aoer_ach_should_send", ov_ach_should_send);
HOST_FUNCTION("aoer_ach_write", ov_ach_write);

void achievements_patch_vtable(uint64_t main_base) {
    uint64_t vt = main_base + VTABLE_OFF;
    if (!plat_mem_readable(vt, 0x30)) return;
    if (LD64(vt + 0x18) != main_base + FN_AVAILABLE ||
        LD64(vt + 0x20) != main_base + FN_SHOULD_SEND ||
        LD64(vt + 0x28) != main_base + FN_WRITE) {
        rt_log("achievements: vtable at main+%#x does not match 1.1.0; skipping bridge", VTABLE_OFF);
        return;
    }
    ST64(vt + 0x18, hostfn_address(ov_ach_available));
    ST64(vt + 0x20, hostfn_address(ov_ach_should_send));
    ST64(vt + 0x28, hostfn_address(ov_ach_write));
    rt_log("achievements: UE5 achievement bridge active (44 events)");
}

void achievements_start(void) {
    plat_mutex_lock(&lock);
    if (!active) {
        snprintf(path, sizeof path, "%s/achievements.json", rt_config()->profile);
        plat_file_mkdir_p(rt_config()->profile);
        unlocked = cJSON_CreateObject();
        rl_ach_set_info("aoer", rt_port_version);
        rl_ach_init("", NULL, NULL);
        restore_locked();
        active = 1;
    }
    plat_mutex_unlock(&lock);
}

void achievements_save_loaded(void) {
    plat_mutex_lock(&lock);
    if (active) rl_ach_save_loaded();
    plat_mutex_unlock(&lock);
}

void achievements_present(void) {
    plat_mutex_lock(&lock);
    if (active) rl_ach_frame();
    plat_mutex_unlock(&lock);
}

void achievements_stop(void) {
    plat_mutex_lock(&lock);
    if (active) {
        persist_locked();
        rl_ach_shutdown();
        cJSON_Delete(unlocked);
        unlocked = NULL;
        memset(earned, 0, sizeof earned);
        active = dirty = readonly = 0;
    }
    plat_mutex_unlock(&lock);
}
