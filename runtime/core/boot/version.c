// The rows of version.h: the fixed addresses of each game build the runtime knows. Read from The Adventures of Elliot 1.1.0's ExeFS:
// - nvn_ret: the instruction after the first of main's two calls to the nvnBootstrapLoader PLT stub (main+0x61ca9f0).
// - sdk_*: the NVN2 driver's proc table, found by tools/gpu/nvn2_procs.py locate().
// - inits: DT_INIT_ARRAYSZ / 8 of each module.
// A field left at 0 turns its feature off.
#include <string.h>

#include "version.h"
#include "host.h"

static const RtVersion versions[] = {
    {
        .number = 1000,  // Keep the internal key used by existing generated code.
        .display = "1.1.0",
        .nvn_ret = 0x146922c,
        .sdk_name_pool = 0xb9a5aa,
        .sdk_name_offsets = 0xb9f90c,
        .sdk_pointers = 0xe056e0,
        .sdk_last_index = 0x2d5,
        .inits = {{"main", 1983}, {"subsdk0", 1}, {"sdk", 91}},
    },
};

const RtVersion *rt_version(void) {
    static const RtVersion *cur;
    if (cur) return cur;
    int v = rt_game()->version;
    for (size_t i = 0; i < sizeof versions / sizeof *versions; i++)
        if (versions[i].number == v) return cur = &versions[i];
    rt_fatal("version: the game code is for game version %d, which this runtime has no addresses for", v);
}

uint64_t rt_main_addr(uint64_t off) {
    if (!off) return 0;
    for (int i = 0; i < ldr_count(); i++)
        if (!strcmp(ldr_module(i)->name, "main")) return ldr_module(i)->base + off;
    rt_fatal("version: main is not loaded");
}
