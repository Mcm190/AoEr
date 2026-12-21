#pragma once

#include <stdint.h>

void achievements_start(void);
void achievements_patch_vtable(uint64_t main_base);
void achievements_save_loaded(void);
void achievements_present(void);
void achievements_stop(void);
int achievements_unlock_utf16(const uint16_t *chars, int32_t len, float progress);
