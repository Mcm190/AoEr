// Buffer textures (NVN_TEXTURE_TARGET_BUFFER): Unreal's typed buffers, Buffer<T> and RWBuffer<T>, which Elliot's
// lighting, culling and indirect arguments go through. A descriptor is a VkBufferView over the guest range's backing,
// where an image has a VkImage of its own, so reads and writes are coherent with storage buffers at the same address.
// Views are kept by range and format until their buffer is destroyed (vk_destroy_count.h: every destruction, VMA's too).
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "nvn_hmap.h"
#include "platform/platform.h"
#include "tex.h"
#include "vk.h"
#include "vk_bufview.h"

typedef struct { VkBuffer buf; VkDeviceSize off, size; uint64_t fmt; } ViewKey;
typedef struct Ent { ViewKey k; VkBufferView view; struct Ent *next; } Ent;   // next: the other views of the buffer
static nvn_hmap by_key = {.klen = sizeof(ViewKey)}, by_buf = {.klen = sizeof(VkBuffer)};   // -> Ent, first Ent
static PlatMutex lock = PLAT_MUTEX_INIT;
static volatile int32_t n_views;

// The texel buffer format and the bytes of a texel; 0 when the device has none.
int vk_bufview_format(int nvn, int storage, VkFormat *f, uint32_t *bytes) {
    static struct { uint8_t known, bytes; VkFormat f; VkFormatFeatureFlags have; } memo[0x9D];   // the same from any thread
    if (nvn <= 0 || nvn >= 0x9D) return 0;
    if (!__atomic_load_n(&memo[nvn].known, __ATOMIC_ACQUIRE)) {
        TexVkFormat t;
        nvn_texdesc d = {.target = NVN_TEXTURE_TARGET_BUFFER, .format = nvn, .width = 1, .height = 1, .depth = 1, .levels = 1};
        nvn_texlayout L;
        nvn_tex_layout(&d, &L);
        // the texture table expands three components to four at the upload; here the shader reads the guest's bytes
        VkFormat v = nvn == NVN_FORMAT_RGB32F ? VK_FORMAT_R32G32B32_SFLOAT : nvn == NVN_FORMAT_RGB32UI ? VK_FORMAT_R32G32B32_UINT
                   : nvn == NVN_FORMAT_RGB32I ? VK_FORMAT_R32G32B32_SINT
                   : tex_vk_format(nvn, &t) && !t.expand_rgb && !t.depth && !t.stencil && !t.astc_bw ? t.vk : VK_FORMAT_UNDEFINED;
        VkFormatProperties p = {0};
        if (v != VK_FORMAT_UNDEFINED) vkGetPhysicalDeviceFormatProperties(vk_ctx()->phys, v, &p);
        memo[nvn].f = v, memo[nvn].bytes = (uint8_t)L.bpb, memo[nvn].have = p.bufferFeatures;
        __atomic_store_n(&memo[nvn].known, 1, __ATOMIC_RELEASE);
    }
    *f = memo[nvn].f, *bytes = memo[nvn].bytes;
    return *bytes && (memo[nvn].have & (storage ? VK_FORMAT_FEATURE_STORAGE_TEXEL_BUFFER_BIT : VK_FORMAT_FEATURE_UNIFORM_TEXEL_BUFFER_BIT));
}

VkBufferView vk_bufview_get(VkBuffer buf, VkDeviceSize off, VkDeviceSize size, VkFormat f) {
    ViewKey k = {buf, off, size, (uint64_t)f};
    plat_mutex_lock(&lock);
    Ent *e = nvn_hm_get(&by_key, &k);
    if (!e) {
        VkBufferViewCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO, .buffer = buf, .format = f,
                                     .offset = off, .range = size};
        e = calloc(1, sizeof *e);
        if (!e) rt_fatal("vk: out of memory (buffer views)");
        e->k = k;
        VkResult r = vkCreateBufferView(vk_ctx()->device, &ci, NULL, &e->view);
        if (r != VK_SUCCESS) rt_fatal("vk: buffer view of %llu bytes, format %d failed (%d)", (unsigned long long)size, (int)f, (int)r);
        e->next = nvn_hm_get(&by_buf, &buf);
        nvn_hm_put(&by_buf, &buf, e);
        nvn_hm_put(&by_key, &k, e);
        plat_inc32(&n_views);
    }
    VkBufferView v = e->view;
    plat_mutex_unlock(&lock);
    return v;
}

void vk_bufview_buffer_gone(VkBuffer buf) {
    if (!n_views) return;
    plat_mutex_lock(&lock);
    Ent *e = nvn_hm_del(&by_buf, &buf);
    while (e) {
        Ent *next = e->next;
        nvn_hm_del(&by_key, &e->k);
        vkDestroyBufferView(vk_ctx()->device, e->view, NULL);
        free(e);
        plat_dec32(&n_views);
        e = next;
    }
    plat_mutex_unlock(&lock);
}
