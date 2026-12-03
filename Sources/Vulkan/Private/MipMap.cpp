#include <Vulkan/Private/MipMap.hpp>
#include <Vulkan/Vulkan-Texture.hpp>
#include <Vulkan/Private/RHIToVulkan.hpp>

namespace TiRHI::Vulkan::Private
{
    bool generateMipMap(Texture& texture, vk::PhysicalDevice physicalDevice, vk::CommandBuffer cmd,
                        vk::AccessFlags desiredAccesFlagAfterOp, vk::ImageLayout desciredImageLayoutAfterOp)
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
            .setDstQueueFamilyIndex(vk::QueueFamilyIgnored)
            .setSubresourceRange(subRessourceRange);

        int32_t mipWidth = texture.getWidth();
        int32_t mipHeight = texture.getHeight();

        for (uint32_t i = 1; i < texture.getLevel(); i++)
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
                .setNewLayout(desciredImageLayoutAfterOp)
                .setSrcAccessMask(vk::AccessFlagBits::eTransferRead)
                .setDstAccessMask(desiredAccesFlagAfterOp);

            cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eFragmentShader, {},
                                {}, {}, barrier);

            if (mipWidth > 1)
                mipWidth /= 2;
            if (mipHeight > 1)
                mipHeight /= 2;
        }

        barrier.subresourceRange.setBaseMipLevel(texture.getLevel() - 1);

        barrier.setOldLayout(vk::ImageLayout::eTransferDstOptimal)
            .setNewLayout(desciredImageLayoutAfterOp)
            .setSrcAccessMask(vk::AccessFlagBits::eTransferWrite)
            .setDstAccessMask(desiredAccesFlagAfterOp);

        cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eFragmentShader, {}, {},
                            {}, barrier);

        return true;
    }
}
