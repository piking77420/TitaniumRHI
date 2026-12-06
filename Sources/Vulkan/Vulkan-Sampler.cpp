#include <Vulkan/Vulkan-Sampler.hpp>
#include <Vulkan/Vulkan-Device.hpp>
#include <Private/RHIToVulkan.hpp>
#include <Vulkan/Vulkan-RHI.hpp>

namespace TiRHI::Vulkan
{
    Sampler::~Sampler()
    {

        auto& defferdDestroy = Device::Private::getDeferredDeletionQueue(getDevice());
        defferdDestroy.retire(getLastFrameUsed(),
                              [uniqueSampler = std::move(m_sampler)]() mutable { uniqueSampler.reset(); });
    }

    bool Sampler::build()
    {
        vk::SamplerCreateInfo info{};
        info.flags = {};
        info.pNext = nullptr;

        namespace toVk = TiRHI::Vulkan::Private;

        // Filtering
        info.magFilter = toVk::toVulkan(getMagFilter());
        info.minFilter = toVk::toVulkan(getMinFilter());
        info.mipmapMode = toVk::toVulkanSamplerMipMapMode(getMipMapFilter());

        // Addressing
        info.addressModeU = toVk::toVulkan(getAddressModeU());
        info.addressModeV = toVk::toVulkan(getAddressModeV());
        info.addressModeW = toVk::toVulkan(getAddressModeW());

        // Mipmapping
        info.mipLodBias = getMipLodBias();
        info.minLod = getMinLod();
        info.maxLod = getMaxLod() == LodClampNone ? VK_LOD_CLAMP_NONE : getMaxLod();

        // Anisotropic filtering
        info.anisotropyEnable = getAnisotropyEnabled();
        info.maxAnisotropy = std::clamp(info.anisotropyEnable ? 1.0f : 0.0f, getMaxAnisotropy(),
                                        getDevice().getSourceAdapter(getRHI()).getProperties().limits.maxAnisotropy);

        // Depth comparison
        info.compareEnable = getDepthCompareEnabled();
        info.compareOp = toVk::toVulkan(getDepthCompareOp());

        // Border
        info.borderColor = vk::BorderColor::eFloatOpaqueBlack;

        // Coordinates
        info.unnormalizedCoordinates = VK_FALSE;

        m_sampler = getDevice().getNativeDevice().createSamplerUnique(info);

        if (m_sampler)
        {
            vk::DebugUtilsObjectNameInfoEXT nameInfo{};
            nameInfo.objectType = vk::ObjectType::eSampler;
            nameInfo.objectHandle = reinterpret_cast<uint64_t>(static_cast<VkSampler>(m_sampler.get()));
            nameInfo.pObjectName = getName().data();

            getDevice().getNativeDevice().setDebugUtilsObjectNameEXT(nameInfo);
        }

        return m_sampler.get();
    }

} // namespace TiRHI::Vulkan
