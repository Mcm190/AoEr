// Views of guest memory as typed buffers (vk_bufview.c).
#pragma once
#include <stdint.h>
#include <vulkan/vulkan.h>

int vk_bufview_format(int nvn_format, int storage, VkFormat *f, uint32_t *texel_bytes);   // 0: not on this device
VkBufferView vk_bufview_get(VkBuffer buf, VkDeviceSize off, VkDeviceSize size, VkFormat f);   // kept; not to be destroyed
