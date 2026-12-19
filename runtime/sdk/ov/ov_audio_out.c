// Elliot uses nn::audio's PCM queue alongside the shared AudioRenderer.
// The guest SDK's name, format and buffer-info accessors read these fields
// directly. Retain the original buffer address until SDL consumes its bytes.
#include <SDL3/SDL.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include "cfg.h"
#include "host.h"
#include "ov.h"
#include "platform/platform.h"

typedef struct { uint32_t rate, channels, format, pad; char name[16]; } Output;
typedef struct { uint64_t next; void *data; uint64_t capacity, bytes; } Buffer;
typedef struct { Buffer *buffer; uint64_t end; } Queued;
typedef struct {
    Output *out;
    uint64_t event, written;
    double played;             // bytes the console's DAC would have taken by now, up to written
    uint64_t clock;            // when played was last moved
    int period, cushion;       // bytes: the device's pull, and what the stream holds past the game's own buffers
    SDL_AudioStream *stream;
    PlatThread *worker;
    Queued slots[32];
    unsigned head, released, tail;
    int running, closing;
} Pcm;

static Pcm devices[4];
static PlatMutex mutex = PLAT_MUTEX_INIT;

static Pcm *lookup(Output *out) {
    for (unsigned i = 0; i < 4; i++) if (devices[i].out == out) return devices + i;
    return NULL;
}

// AOER_AUDIO_STATS=1: how the device's pulls meet what the game queued. AOER_AUDIO_DUMP=FILE: the game's PCM, raw.
static struct { uint64_t pulls, shorts, short_bytes, appends; int max_pull, min_buf, max_buf; unsigned max_depth; } st;
static FILE *dump;

static void SDLCALL pulled(void *arg, SDL_AudioStream *stream, int additional, int total) {
    (void)arg, (void)stream;
    st.pulls++;
    if (total > st.max_pull) st.max_pull = total;
    if (additional > 0) st.shorts++, st.short_bytes += (uint64_t)additional;
}

static void note_append(const Pcm *p, const Buffer *b) {
    if (dump) fwrite(b->data, 1, b->bytes, dump);
    if (!cfg_bool("AOER_AUDIO_STATS")) return;
    int n = (int)b->bytes;
    if (!st.min_buf || n < st.min_buf) st.min_buf = n;
    if (n > st.max_buf) st.max_buf = n;
    if (p->tail - p->released > st.max_depth) st.max_depth = p->tail - p->released;
    if (++st.appends % 400) return;
    rt_log("audio out: %u Hz, %u channels; buffers of %d-%d bytes, at most %u queued; device pulls up to %d bytes, "
           "%llu of %llu short (%llu bytes)", p->out->rate, p->out->channels, st.min_buf, st.max_buf, st.max_depth,
           st.max_pull, (unsigned long long)st.shorts, (unsigned long long)st.pulls, (unsigned long long)st.short_bytes);
    st.shorts = st.pulls = st.short_bytes = 0;
}

static void monitor(void *arg) {
    Pcm *p = arg;
    for (;;) {
        plat_mutex_lock(&mutex);
        if (p->closing) {
            plat_mutex_unlock(&mutex);
            return;
        }
        uint64_t now = plat_now_ns();
        if (p->running && p->released != p->tail) {
            // The console frees a buffer when its DAC has played it, in step with time. SDL's device takes a whole
            // period at once (1024 frames), more than the three 240-frame buffers Elliot keeps queued: freed by what
            // the device took, every pull came up short (30 % silence at 47 Hz, a harsh buzz). So buffers are freed by
            // the clock, and the stream holds a cushion the device pulls from.
            double speed = 1;
            if (p->stream) {
                // the two clocks drift: lag, what the device has left past the clock's position, is held at its target
                int n = SDL_GetAudioStreamQueued(p->stream);
                double lag = n - ((double)p->written - p->played), target = p->cushion - p->period / 2.0;
                double e = (target - lag) / p->cushion * 0.01;
                speed += e > 0.01 ? 0.01 : e < -0.01 ? -0.01 : e;
            }
            p->played += (double)(now - p->clock) * 1e-9 * p->out->rate * p->out->channels * 2 * speed;
            if (p->played > (double)p->written) p->played = (double)p->written;
            uint64_t played = (uint64_t)p->played;
            unsigned before = p->released;
            while (p->released != p->tail && p->slots[p->released % 32].end <= played) p->released++;
            if (before != p->released && p->event) kern_signal_system_event(p->event);
        }
        p->clock = now;
        plat_mutex_unlock(&mutex);
        plat_sleep_ms(2);
    }
}

static void open_output(Cpu *c, int with_event) {
    Output *out = arg_p(c, 0);
    const uint32_t *param = arg_p(c, 1 + with_event);
    unsigned channels = param[1] & 0xffff;
    *out = (Output){param[0] ? param[0] : 48000, channels == 6 ? 6 : 2, 2, 0, "DeviceOut"};
    uint64_t event = with_event ? arg_x(c, 1) : 0;
    if (event) kern_bind_system_event(c, event, 1);
    plat_mutex_lock(&mutex);
    Pcm *p = lookup(NULL);
    if (!p || lookup(out)) {
        plat_mutex_unlock(&mutex);
        ret_x(c, 0x1099);
        return;
    }
    *p = (Pcm){.out = out, .event = event};
    SDL_AudioSpec fmt = {SDL_AUDIO_S16, (int)out->channels, (int)out->rate};
    const char *mode = cfg_get("AOER_AUDIO");
    if ((!mode || strcmp(mode, "none")) && !cfg_get("AOER_AUDIO_OFF") && SDL_InitSubSystem(SDL_INIT_AUDIO))
        p->stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &fmt, NULL, NULL);
    SDL_AudioSpec dev;
    int frames = 0;
    if (!p->stream || !SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(p->stream), &dev, &frames) || frames <= 0 || dev.freq <= 0)
        dev.freq = 48000, frames = 1024;
    int frame = (int)out->channels * 2, per = (int)((int64_t)frames * (int)out->rate / dev.freq);
    p->period = per * frame;
    p->cushion = (per + (int)out->rate / 100) * frame;   // a pull and 10 ms for a late game thread
    p->clock = plat_now_ns();
    if (p->stream && cfg_bool("AOER_AUDIO_STATS")) SDL_SetAudioStreamGetCallback(p->stream, pulled, NULL);
    if (!dump && cfg_get("AOER_AUDIO_DUMP")) dump = fopen(cfg_get("AOER_AUDIO_DUMP"), "wb");
    p->worker = plat_thread_new(monitor, p, "AudioOut");
    if (!p->worker) {
        if (p->stream) SDL_DestroyAudioStream(p->stream);
        *p = (Pcm){0};
    }
    int ok = p->worker != NULL;
    plat_mutex_unlock(&mutex);
    ret_x(c, ok ? 0 : 0x1099);
}
static void open_default(Cpu *c) { open_output(c, 0); }
static void open_event(Cpu *c) { open_output(c, 1); }

static void close_output(Cpu *c) {
    plat_mutex_lock(&mutex);
    Pcm *p = lookup(arg_p(c, 0));
    if (!p || p->closing) { plat_mutex_unlock(&mutex); return; }
    p->closing = 1;
    plat_mutex_unlock(&mutex);
    plat_thread_join(p->worker);
    plat_mutex_lock(&mutex);
    if (p->stream) SDL_DestroyAudioStream(p->stream);
    *p = (Pcm){0};
    plat_mutex_unlock(&mutex);
}

static void set_running(Cpu *c, int on) {
    plat_mutex_lock(&mutex);
    Pcm *p = lookup(arg_p(c, 0));
    if (p && on != p->running) {
        p->running = on;
        if (on) {
            p->clock = plat_now_ns();
            if (p->stream) SDL_ResumeAudioStreamDevice(p->stream);
        } else {
            if (p->stream) SDL_PauseAudioStreamDevice(p->stream);
        }
    }
    plat_mutex_unlock(&mutex);
    ret_x(c, p ? 0 : 0x1099);
}
static void start(Cpu *c) { set_running(c, 1); }
static void stop(Cpu *c) { set_running(c, 0); }
static void state(Cpu *c) {
    plat_mutex_lock(&mutex);
    Pcm *p = lookup(arg_p(c, 0));
    ret_x(c, !(p && p->running));
    plat_mutex_unlock(&mutex);
}

static void append(Cpu *c) {
    plat_mutex_lock(&mutex);
    Pcm *p = lookup(arg_p(c, 0));
    Buffer *b = arg_p(c, 1);
    int ok = p && !p->closing && b && b->data && b->bytes <= b->capacity && b->bytes <= INT_MAX &&
             p->tail - p->head < 32;
    if (ok && p->stream) {
        float gain = cfg_int("AOER_MUTE") ? 0 : (float)cfg_double("AOER_VOLUME") / 100.0f;
        SDL_SetAudioStreamGain(p->stream, gain);
        if (!SDL_GetAudioStreamQueued(p->stream)) {   // the start, or the game fell behind: the cushion again
            static const uint8_t silence[4800];
            for (int left = p->cushion; left > 0; left -= (int)sizeof silence)
                SDL_PutAudioStreamData(p->stream, silence, left < (int)sizeof silence ? left : (int)sizeof silence);
        }
        ok = SDL_PutAudioStreamData(p->stream, b->data, (int)b->bytes);
    }
    if (ok) {
        if (p->tail == p->released) p->played = (double)p->written, p->clock = plat_now_ns();
        p->written += b->bytes;
        p->slots[p->tail++ % 32] = (Queued){b, p->written};
        note_append(p, b);
    }
    plat_mutex_unlock(&mutex);
    ret_x(c, ok);
}
static void release_buffer(Cpu *c) {
    plat_mutex_lock(&mutex);
    Pcm *p = lookup(arg_p(c, 0));
    Buffer *b = p && p->head != p->released ? p->slots[p->head++ % 32].buffer : NULL;
    plat_mutex_unlock(&mutex);
    ret_x(c, (uintptr_t)b);
}
HOST_OVERRIDE("_ZN2nn5audio19OpenDefaultAudioOutEPNS0_8AudioOutERKNS0_17AudioOutParameterE", open_default);
HOST_OVERRIDE("_ZN2nn5audio19OpenDefaultAudioOutEPNS0_8AudioOutEPNS_2os11SystemEventERKNS0_17AudioOutParameterE", open_event);
HOST_OVERRIDE("_ZN2nn5audio13CloseAudioOutEPNS0_8AudioOutE", close_output);
HOST_OVERRIDE("_ZN2nn5audio13StartAudioOutEPNS0_8AudioOutE", start);
HOST_OVERRIDE("_ZN2nn5audio12StopAudioOutEPNS0_8AudioOutE", stop);
HOST_OVERRIDE("_ZN2nn5audio16GetAudioOutStateEPKNS0_8AudioOutE", state);
HOST_OVERRIDE("_ZN2nn5audio20AppendAudioOutBufferEPNS0_8AudioOutEPNS0_14AudioOutBufferE", append);
HOST_OVERRIDE("_ZN2nn5audio25GetReleasedAudioOutBufferEPNS0_8AudioOutE", release_buffer);
