#include <Vulkan/Private/Transition.hpp>
#include <Vulkan/Vulkan-Buffer.hpp>
#include <Vulkan/Vulkan-Texture.hpp>

namespace TiRHI::Vulkan::Private
{
    vk::BufferMemoryBarrier makeBufferBarrier(Buffer& buffer, ResourceState current, ResourceState target)
    {
        using namespace Private;

        vk::BufferMemoryBarrier barrier{};

        barrier.srcAccessMask = getAccessMask(current);
        barrier.dstAccessMask = getAccessMask(target);

        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;

        barrier.buffer = buffer.getVkBufferFrame();
        barrier.offset = 0;
        barrier.size = VK_WHOLE_SIZE;

        return barrier;
    }

    vk::ImageMemoryBarrier makeImageBarrier(const Texture& texture, ResourceState current, ResourceState target,
                                            uint32_t baseMipLevel, uint32_t levelCout, uint32_t baseLayer,
                                            uint32_t layerCount)
    {
        using namespace Private;

        vk::ImageSubresourceRange range{};
        range.aspectMask = imageAspectFlagBitsFromFormat(texture.getFormat());
        range.baseMipLevel = baseMipLevel;
        range.levelCount = levelCout == TextureSubresourceRange::All ? VK_REMAINING_MIP_LEVELS : levelCout;
        range.baseArrayLayer = baseLayer;
        range.layerCount = layerCount == TextureSubresourceRange::All ? VK_REMAINING_ARRAY_LAYERS : layerCount;

        vk::ImageMemoryBarrier barrier{};

        barrier.oldLayout = Vulkan::Private::toVulkanImageLayout(current);
        barrier.newLayout = Vulkan::Private::toVulkanImageLayout(target);

        barrier.srcAccessMask = getAccessMask(current);
        barrier.dstAccessMask = getAccessMask(target);

        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;

        barrier.image = Texture::Private::getImage(texture);
        barrier.subresourceRange = range;

        return barrier;
    }

    vk::ImageMemoryBarrier makeImageBarrier(const Texture& texture, ResourceState current, ResourceState target,
                                            const TextureSubresourceRange& range)
    {
        return makeImageBarrier(texture, current, target, range.getBaseMipLevel(), range.getMipLevelCount(),
                                range.getBaseArrayLayer(), range.getArrayLayerCount());
    }

} // namespace TiRHI::Vulkan::Private
