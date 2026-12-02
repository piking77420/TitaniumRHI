#ifndef TITANIUM_VULKAN_PRIVATE_MIP_MAP_H
#define TITANIUM_VULKAN_PRIVATE_MIP_MAP_H

#include <Vulkan/Vulkan-Header.hpp>

namespace TiRHI::Vulkan
{
    class Texture;
}

namespace TiRHI::Vulkan::Private
{
    bool generateMipMap(Texture& texture, vk::PhysicalDevice physicalDevice, vk::CommandBuffer cmd, int32_t texWidth,
                        int32_t texHeight, uint32_t mipLevels);
}

#endif // TITANIUM_VULKAN_PRIVATE_MIP_MAP_H
