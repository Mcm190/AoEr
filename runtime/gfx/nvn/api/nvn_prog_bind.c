// NVN front end, command-buffer slice: programs bound stage by stage.
//
// nvnCommandBufferBindProgram names the stages it changes. Unreal makes one program for each shader and binds them
// apart: the vertex program with stages 0x1, the pixel program with 0x2, then NULL for the geometry (0x4) and mesh
// (0x80) stages. The replay holds one program at a time (VkExec.prog), so the last bind hid the ones before it and no
// draw had a vertex stage. Here the binds only change what the command buffer has bound, and the next draw or dispatch
// records one OP_BIND_PROGRAM: the game's own program when one serves every stage, else a program joined from the bound
// ones, made once for each set (its serial is the key of every table behind the replay).
//
// Graphics and compute are apart, as on the console: a dispatch between two draws leaves the graphics programs bound.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cfg.h"
#include "gfx.h"
#include "host.h"
#include "nvn_api.h"
#include "nvn_hmap.h"
#include "nvn_cmd_internal.h"
#include "platform/platform.h"

#define STAGES 8
#define CS_BIT (1u << 5)
#define ALL_BITS 0xffu

typedef struct {
    const prog_t *prog[STAGES];
    uint32_t known;            // stages bound (or unbound with NULL) since BeginRecording
    uint32_t emitted_bits;     // the stages of the last OP_BIND_PROGRAM of this recording, 0: none
    const prog_t *emitted;
    uint64_t emitted_serial;
} Binds;

// Guest command buffer -> its binds. NVNcommandBuffer has no room left (cmd_t fills its 0xa0 bytes). An entry stays
// for the run: the games reuse a few hundred command buffers.
static PlatMutex binds_lock = PLAT_MUTEX_INIT;
static nvn_hmap64 binds_of;

static Binds *binds(const cmd_t *o) {
    static _Thread_local const cmd_t *last;
    static _Thread_local Binds *last_b;
    if (last == o) return last_b;
    plat_mutex_lock_shared(&binds_lock);
    Binds *b = nvn_hm64_get(&binds_of, (uintptr_t)o);
    plat_mutex_unlock_shared(&binds_lock);
    if (!b) {
        plat_mutex_lock(&binds_lock);
        b = nvn_hm64_get(&binds_of, (uintptr_t)o);
        if (!b) {
            b = calloc(1, sizeof *b);
            if (!b) rt_fatal("nvn: out of memory (program binds)");
            nvn_hm64_put(&binds_of, (uintptr_t)o, b);
        }
        plat_mutex_unlock(&binds_lock);
    }
    last = o, last_b = b;
    return b;
}

// ---------- joined programs
typedef struct Joined {
    struct Joined *next;
    uint64_t key[STAGES];      // the programs' serials by stage, 0: none
    prog_t prog;
} Joined;
#define JOINED_N 4096
static PlatMutex joined_lock = PLAT_MUTEX_INIT;
static Joined *joined[JOINED_N];

// A capture (AOER_CAPTURE, gfx/cap) holds the recordings' pointers as they are, and these programs are the host's, not
// the guest's: a run that may capture takes them from a block at a fixed address, saved beside the capture and put back
// there by the replay. Linux; elsewhere such a capture does not replay.
#ifdef __linux__
#include <sys/mman.h>
#define CAP_AT ((uint8_t *)0x6a0000000000ull)
#define CAP_BYTES (256ull << 20)
static uint64_t cap_used;   // joined_lock

static int cap_block(void) {
    return mmap(CAP_AT, CAP_BYTES, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0) ==
           (void *)CAP_AT;
}

int nvn_joined_save(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    plat_mutex_lock(&joined_lock);
    size_t n = fwrite(CAP_AT, 1, cap_used, f);
    int ok = n == cap_used;
    plat_mutex_unlock(&joined_lock);
    return fclose(f) == 0 && ok;
}

int nvn_joined_load(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f || !cap_block()) return f ? fclose(f), 0 : 0;
    cap_used = fread(CAP_AT, 1, CAP_BYTES, f);
    return fclose(f), 1;
}

static Joined *joined_new(void) {
    static int on = -1;
    plat_mutex_lock(&joined_lock);
    if (on < 0) {
        const char *e = cfg_get("AOER_CAPTURE");
        on = e && strcmp(e, "0") && cap_block();
    }
    Joined *n = NULL;
    const uint64_t size = (sizeof(Joined) + 63) & ~63ull;
    if (on && cap_used + size <= CAP_BYTES) n = (Joined *)(void *)(CAP_AT + cap_used), cap_used += size;
    plat_mutex_unlock(&joined_lock);
    return n ? n : calloc(1, sizeof *n);
}
static void joined_drop(Joined *n) {
    if ((uint8_t *)n < CAP_AT || (uint8_t *)n >= CAP_AT + CAP_BYTES) free(n);
}
#else
int nvn_joined_save(const char *path) { return (void)path, 0; }
int nvn_joined_load(const char *path) { return (void)path, 0; }
static Joined *joined_new(void) { return calloc(1, sizeof(Joined)); }
static void joined_drop(Joined *n) { free(n); }
#endif

static const prog_t *join(const prog_t *const p[STAGES], uint32_t bits) {
    uint64_t key[STAGES] = {0}, h = 0;
    for (int s = 0; s < STAGES; s++) {
        if (bits >> s & 1 && p[s]) key[s] = p[s]->serial;
        h = (h ^ key[s]) * 0x9E3779B97F4A7C15ull;
        h ^= h >> 32;
    }
    Joined **head = &joined[h & (JOINED_N - 1)], *j;
    plat_mutex_lock_shared(&joined_lock);
    for (j = *head; j && memcmp(j->key, key, sizeof key); j = j->next) {}
    plat_mutex_unlock_shared(&joined_lock);
    if (j) return &j->prog;
    Joined *n = joined_new();
    if (!n) rt_fatal("nvn: out of memory (joined program)");
    memcpy(n->key, key, sizeof key);
    n->prog.magic = NVN_PROG_MAGIC;
    for (int s = 0; s < STAGES; s++) {
        if (!key[s]) continue;
        for (uint32_t i = 0; i < p[s]->nstage && i < 6; i++) {
            const NVNshaderData *sd = &p[s]->sd[i];
            if (!sd->control || !sd->data) continue;
            if (nvn2_program_stage(sd->control, (const uint8_t *)(uintptr_t)sd->data) != s) continue;
            if (n->prog.nstage == 6) rt_fatal("nvn: more than 6 graphics stages bound");
            n->prog.sd[n->prog.nstage++] = *sd;
            break;
        }
    }
    n->prog.serial = nvn_new_serial();
    plat_mutex_lock(&joined_lock);
    for (j = *head; j && memcmp(j->key, key, sizeof key); j = j->next) {}
    if (!j) n->next = *head, *head = n, j = n, n = NULL;
    plat_mutex_unlock(&joined_lock);
    joined_drop(n);   // another thread made the same set first
    return &j->prog;
}

// ---------- the command buffer's side
void cmd_prog_begin(cmd_t *o) { memset(binds(o), 0, sizeof(Binds)); }

void cmd_prog_called(cmd_t *o) { binds(o)->emitted_bits = 0; }   // the called recording bound its own programs

void cmd_prog_bind(cmd_t *o, const prog_t *p, uint32_t stages) {
    Binds *b = binds(o);
    stages &= ALL_BITS;
    for (int s = 0; s < STAGES; s++)
        if (stages >> s & 1) b->prog[s] = p;
    b->known |= stages;
}

// Before a draw (compute 0) or a dispatch (1) is recorded.
void cmd_prog_flush(cmd_t *o, int compute) {
    Binds *b = binds(o);
    uint32_t bits = compute ? CS_BIT : ALL_BITS & ~CS_BIT;
    if (!(b->known & bits)) return;   // nothing bound here: what the queue has from the recording before
    const prog_t *one = NULL;
    int many = 0;
    for (int s = 0; s < STAGES; s++) {
        const prog_t *p = bits >> s & 1 ? b->prog[s] : NULL;
        if (!p) continue;
        if (!one) one = p;
        else if (p != one) many = 1;
    }
    if (many) one = join(b->prog, bits);
    uint64_t serial = one ? one->serial : 0;
    if (b->emitted_bits == bits && b->emitted == one && b->emitted_serial == serial) return;
    b->emitted_bits = bits, b->emitted = one, b->emitted_serial = serial;
    size_t hw = o->hw_used, last = o->last_rec;   // BindProgram accounted for its command memory
    *REC(o, OP_BIND_PROGRAM, p_bind_program) = (p_bind_program){one, (int)bits};
    o->hw_used = hw, o->last_rec = last;
}
