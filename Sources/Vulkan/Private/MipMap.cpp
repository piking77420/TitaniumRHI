#include <Vulkan/Private/MipMap.hpp>
#include <Vulkan/Vulkan-Texture.hpp>
#include <Vulkan/Private/RHIToVulkan.hpp>

namespace TiRHI::Vulkan::Private
{
    bool generateMipMap(Texture& texture, vk::PhysicalDevice physicalDevice, vk::CommandBuffer cmd, int32_t texWidth,
                        int32_t texHeight, uint32_t mipLevels)
    {

        const vk::Format format = Private::toVulkan(texture.getFormat());

        // Check if image format supports linear blitting
        const vk::FormatProperties formatProperties = physicalDevice.getFormatProperties(format);
        if (!(formatProperties.optimalTilingFeatures & vk::FormatFeatureFlagBits::eSampledImageFilterLinear))
        {
            RHI_LOG_ERROR(std::format(L"Texture {} with format {} dont support eSampledImageFilterLinear",
                                      texture.getNameW(), toWString(texture.getFormat())),
                          RhiApi::Vulkan);
            return false;
        }

        /*
            Initial barrier
        */

        vk::ImageSubresourceRange subRessourceRange{};
        subRessourceRange.setAspectMask(Private::imageAspectFlagBitsFromFormat(texture.getFormat()))
            .setBaseArrayLayer(0)
            .setLayerCount(1)
            .setLevelCount(1);

        vk::ImageMemoryBarrier barrier{};
        barrier.setImage(Texture::Private::getImage(texture))
            .setSrcQueueFamilyIndex(vk::QueueFamilyIgnored)
            .setSrcQueueFamilyIndex(vk::QueueFamilyIgnored)
            .setSubresourceRange(subRessourceRange);

        int32_t mipWidth = texWidth;
        int32_t mipHeight = texHeight;

        for (uint32_t i = 1; i < mipLevels; i++)
        {
            if ((i - 1) != 0) // skip first barrier user should place it
            {
                barrier.subresourceRange.baseMipLevel = i - 1;
                barrier.setOldLayout(vk::ImageLayout::eTransferDstOptimal)
                    .setNewLayout(vk::ImageLayout::eTransferSrcOptimal)
                    .setSrcAccessMask(vk::AccessFlagBits::eTransferWrite)
                    .setDstAccessMask(vk::AccessFlagBits::eTransferRead);
                cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eTransfer, {}, {},
                                    {}, barrier);
            }

            vk::ImageBlit blit{};

            blit.setSrcOffsets({vk::Offset3D{0, 0, 0}, vk::Offset3D{mipWidth, mipHeight, 1}});

            blit.setSrcSubresource(vk::ImageSubresourceLayers{}
                                       .setAspectMask(vk::ImageAspectFlagBits::eColor)
                                       .setMipLevel(i - 1)
                                       .setBaseArrayLayer(0)
                                       .setLayerCount(1));

            blit.setDstOffsets(
                {vk::Offset3D{0, 0, 0}, vk::Offset3D{std::max(1, mipWidth / 2), std::max(1, mipHeight / 2), 1}});

            blit.setDstSubresource(vk::ImageSubresourceLayers{}
                                       .setAspectMask(vk::ImageAspectFlagBits::eColor)
                                       .setMipLevel(i)
                                       .setBaseArrayLayer(0)
                                       .setLayerCount(1));
            cmd.blitImage(barrier.image, vk::ImageLayout::eTransferSrcOptimal, barrier.image,
                          vk::ImageLayout::eTransferDstOptimal, 1, &blit, vk::Filter::eLinear);

            barrier.setOldLayout(vk::ImageLayout::eTransferSrcOptimal)
                .setNewLayout(vk::ImageLayout::eShaderReadOnlyOptimal)
                .setSrcAccessMask(vk::AccessFlagBits::eTransferRead)
                .setDstAccessMask(vk::AccessFlagBits::eShaderRead);

            cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eFragmentShader, {},
                                {}, {}, barrier);

            if (mipWidth > 1)
                mipWidth /= 2;
            if (mipHeight > 1)
                mipHeight /= 2;
        }

        barrier.subresourceRange.setBaseMipLevel(mipLevels - 1);

        barrier.setOldLayout(vk::ImageLayout::eTransferDstOptimal)
            .setNewLayout(vk::ImageLayout::eShaderReadOnlyOptimal)
            .setSrcAccessMask(vk::AccessFlagBits::eTransferWrite)
            .setDstAccessMask(vk::AccessFlagBits::eShaderRead);

        cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eFragmentShader, {}, {},
                            {}, barrier);

        return true;
    }
}
