#include <Vulkan/Private/MipMap.hpp>
#include <Vulkan/Vulkan-Texture.hpp>
#include <Vulkan/Private/RHIToVulkan.hpp>
#include <Vulkan/Private/Transition.hpp>

namespace TiRHI::Vulkan::Private
{
    bool generateMipMap(Texture& texture, vk::PhysicalDevice physicalDevice, vk::CommandBuffer cmd,
                        ResourceState afterOpState)
    {
        const uint32_t mipCount = texture.getLevel();

        if (mipCount <= 1)
            return true;

        const vk::Format format = Private::toVulkan(texture.getFormat());
        const vk::Image image = Texture::Private::getImage(texture);
        const vk::ImageAspectFlags aspectFlag = imageAspectFlagBitsFromFormat(texture.getFormat());

        constexpr uint32_t layer = 0;

        const auto recordBarrier = [&](ResourceState oldState, ResourceState newState, uint32_t mip)
        {
            const auto& transition = transitionMap[getResourceCombinaisonIndex(oldState, newState)];

            const vk::ImageMemoryBarrier barrier = makeImageBarrier(texture, oldState, newState, mip, 1, layer, 1);

            cmd.pipelineBarrier(transition.srcPipelineStageFlag, transition.dstPipelineStageFlag,
                                transition.dependencyFlags, {}, {}, barrier);

            texture.setState(mip, layer, newState);
        };

        const vk::FormatProperties formatProperties = physicalDevice.getFormatProperties(format);

        constexpr vk::FormatFeatureFlags requiredFeatures = vk::FormatFeatureFlagBits::eBlitSrc |
                                                            vk::FormatFeatureFlagBits::eBlitDst |
                                                            vk::FormatFeatureFlagBits::eSampledImageFilterLinear;

        if ((formatProperties.optimalTilingFeatures & requiredFeatures) != requiredFeatures)
        {
            RHI_LOG_ERROR(std::format(L"Texture {} with format {} does not support linear mip blitting",
                                      texture.getNameW(), toWString(texture.getFormat())),
                          RhiApi::Vulkan);
            return false;
        }

        int32_t mipWidth = static_cast<int32_t>(texture.getWidth());
        int32_t mipHeight = static_cast<int32_t>(texture.getHeight());

        for (uint32_t mip = 1; mip < mipCount; ++mip)
        {
            // Mip 0 must already be CopySource. Each later source mip was left
            // in afterOpState by the previous iteration.
            if (mip > 1)
            {
                const ResourceState sourceState = texture.getState(mip - 1, layer);

                if (sourceState != ResourceState::CopySource)
                    recordBarrier(sourceState, ResourceState::CopySource, mip - 1);
            }

            const int32_t nextMipWidth = std::max(1, mipWidth / 2);
            const int32_t nextMipHeight = std::max(1, mipHeight / 2);

            vk::ImageBlit blit{};

            blit.setSrcOffsets({vk::Offset3D{0, 0, 0}, vk::Offset3D{mipWidth, mipHeight, 1}});

            blit.setSrcSubresource(vk::ImageSubresourceLayers{}
                                       .setAspectMask(aspectFlag)
                                       .setMipLevel(mip - 1)
                                       .setBaseArrayLayer(layer)
                                       .setLayerCount(1));

            blit.setDstOffsets({vk::Offset3D{0, 0, 0}, vk::Offset3D{nextMipWidth, nextMipHeight, 1}});

            blit.setDstSubresource(vk::ImageSubresourceLayers{}
                                       .setAspectMask(aspectFlag)
                                       .setMipLevel(mip)
                                       .setBaseArrayLayer(layer)
                                       .setLayerCount(1));

            cmd.blitImage(image, vk::ImageLayout::eTransferSrcOptimal, image, vk::ImageLayout::eTransferDstOptimal, 1,
                          &blit, vk::Filter::eLinear);

            // The source is finished being used. The destination mip was written
            // in CopyDestination and is now ready for its final state.
            recordBarrier(ResourceState::CopySource, afterOpState, mip - 1);

            recordBarrier(ResourceState::CopyDestination, afterOpState, mip);

            mipWidth = nextMipWidth;
            mipHeight = nextMipHeight;
        }

        return true;
    }
}
