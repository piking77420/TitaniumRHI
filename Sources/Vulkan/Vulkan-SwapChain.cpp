#include <Vulkan/Vulkan-SwapChain.hpp>
#include <span>

#include <vulkan/vulkan.hpp>
#include <Vulkan/Vulkan-RHI.hpp>
#include <vulkan/Vulkan-Instance.hpp>
#include <Vulkan/Vulkan-Header.hpp>
#include <Vulkan/Vulkan-Device.hpp>
#include <Vulkan/Vulkan-Surface.hpp>
#include <Vulkan/Private/RHIToVulkan.hpp>
#include <Vulkan/Private/VulkanToRHI.hpp>
#include <Vulkan/Vulkan-CommandList.hpp>

namespace TiRHI::Vulkan
{
    SwapChain::SwapChain(Device& device)
        : BaseSwapChain(device)
    {
    }

    SwapChain::~SwapChain()
    {
        // we need to wiat that all present work has to finish before destroying swapchian
        m_presentQueue.waitIdle();
    }

    SwapChain::SwapChain(SwapChain&& other) noexcept
        : SwapChain(other.getDevice())
    {
        *this = std::move(other);
    }

    SwapChain& SwapChain::operator=(SwapChain&& other) noexcept
    {
        if (this == &other)
            return *this;

        assert(&getDevice() == &other.getDevice());
        m_renderTargets.clear();
        m_textures.clear();
        BaseSwapChain::operator=(std::move(other));
        m_swapchain = std::move(other.m_swapchain);
        m_currentFormat = other.m_currentFormat;
        m_swapChainSupportDetails = std::move(other.m_swapChainSupportDetails);
        m_synchronisations = std::move(other.m_synchronisations);
        m_imageIndex = std::exchange(other.m_imageIndex, 0);
        m_presentQueue = std::exchange(other.m_presentQueue, vk::Queue{});
        for (auto& target : m_renderTargets)
            target.setRenderPassDescriptor(&m_renderPassDescriptor);
        return *this;
    }

    bool SwapChain::build(Surface& surface)
    {
        if (!BaseSwapChain::build())
        {
            return false;
        }

        m_presentQueue = getDevice().getNativePresentQueue();
        if (m_presentQueue == VK_NULL_HANDLE)
        {
            RHI_LOG_ERROR(L"Failed to retreive device present queue", RhiApi::Vulkan);
            return false;
        }

        return recreateSwapChain(surface) && createSyncObjects();
    }

    AcquiredFrame SwapChain::acquireNextImage()
    {
        // TODO CHECK IF SUBOTIMAL
        // TODO MAY MOVE ACQUIRE IMAGE AT THE END 
        // AFTER ALL we can record a frame before submiting
        // the latest call shoudl be juste before submit
        {
            const vk::ResultValue<uint32_t> result = getDevice().getNativeDevice().acquireNextImageKHR(
                m_swapchain.get(), std::numeric_limits<uint64_t>::max(), getNativeImageAvailableSemaphore());

            VulkanCheckErrorStatus(result.result);
            m_imageIndex = result.value;
            if (result.result != vk::Result::eSuccess)
                return AcquiredFrame(false);
        }

        { 
            /*
            // handle out of order swap chain
            if (m_imageCount > getDevice().getRHI().getFrameInFlight() &&
                (m_synchronisations[m_imageIndex].imageInFlight != VK_NULL_HANDLE) &&
                m_synchronisations[m_imageIndex].imageInFlight != getDevice().getNativeInFlightFence())
            {
                vk::Result result = getDevice().getNativeDevice().waitForFences(
                    m_synchronisations[m_imageIndex].imageInFlight, vk::True, std::numeric_limits<uint64_t>::max());
                VulkanCheckErrorStatus(result);
            }
            m_synchronisations[m_imageIndex].imageInFlight = getDevice().getNativeInFlightFence();*/
        }

        AcquiredFrame acquiredFrame(true);

        // clang-format off
        acquiredFrame
            .setImageAvailableSemaphore(getNativeImageAvailableSemaphore())
            .setRenderFinishSemaphore(getNativeRenderFinishedSemaphore())
            .setSwapChainImageIndex(m_imageIndex)
            .setSwapChain(m_swapchain.get());
        // clang-format on
        return acquiredFrame;
    }

    vk::SwapchainCreateInfoKHR SwapChain::getSwapChainCreateInfo(Surface& surface) const
    {
        vk::SurfaceKHR vkSurface = surface.getSurfaceNative();

        vk::PresentModeKHR presentMode = getPresentMode();
        vk::Extent2D getExtend = getExtent2D();

        vk::SwapchainCreateInfoKHR vkSwapChainCreateInfo{};
        // clang-format off
        vkSwapChainCreateInfo
            .setSurface(vkSurface)
            .setMinImageCount(m_imageCount)
            .setImageExtent(getExtend)
            .setImageFormat(m_currentFormat.format)
            .setImageColorSpace(m_currentFormat.colorSpace)
            .setImageArrayLayers(1)
            .setImageUsage(vk::ImageUsageFlagBits::eColorAttachment)
            .setImageSharingMode(
                getDevice().getNativePresentQueue() == getDevice().getNativeGraphicQueue() 
                ? vk::SharingMode::eExclusive 
                : vk::SharingMode::eConcurrent)
            .setQueueFamilyIndexCount(1)
            .setPreTransform(m_swapChainSupportDetails.capabilities.currentTransform)
            .setCompositeAlpha(vk::CompositeAlphaFlagBitsKHR::eOpaque)
            .setPresentMode(presentMode)
            .setClipped(vk::True);

        // clang-format on

        return vkSwapChainCreateInfo;
    }

    bool SwapChain::recreateSwapChain(Surface& surface)
    {
        /// keep previous one
        vk::UniqueSwapchainKHR oldSwapchain = std::move(m_swapchain);

        // Destroy resources referencing old swapchain images FIRST
        m_renderTargets.clear();
        m_textures.clear();

        vk::Device vkDevice = getDevice().getNativeDevice();
        vk::PhysicalDevice physicalDevice = getDevice().getNativePhysicalDevice();
        vk::SurfaceKHR vkSurface = surface.getSurfaceNative();

        m_swapChainSupportDetails.capabilities = physicalDevice.getSurfaceCapabilitiesKHR(vkSurface);
        m_swapChainSupportDetails.formats = physicalDevice.getSurfaceFormatsKHR(vkSurface);
        m_swapChainSupportDetails.presentModes = physicalDevice.getSurfacePresentModesKHR(vkSurface);

        m_imageCount = std::max(m_imageCount, m_swapChainSupportDetails.capabilities.minImageCount);

        if (m_swapChainSupportDetails.capabilities.maxImageCount > 0)
        {
            m_imageCount = std::min(m_imageCount, m_swapChainSupportDetails.capabilities.maxImageCount);
        }
        m_imageCount = std::clamp(m_imageCount, m_swapChainSupportDetails.capabilities.minImageCount,
                                  m_swapChainSupportDetails.capabilities.maxImageCount);

        m_currentFormat = getSurfaceFormat();

        // render pass check
        {
            std::span colorAttachement = m_renderPassDescriptor.getColorAttachements();
            if (colorAttachement.empty() || colorAttachement[0].format != Private::toRhi(m_currentFormat.format))
            {
                if (!createRenderPassDescriptor())
                {
                    RHI_LOG_ERROR(L"Failed to create render pass descriptor of swapChain", RhiApi::Vulkan);
                    return false;
                }
            }
        }

        vk::SwapchainCreateInfoKHR createInfo = getSwapChainCreateInfo(surface);
        createInfo.setOldSwapchain(oldSwapchain ? oldSwapchain.get() : VK_NULL_HANDLE);

        m_format = Private::toRhi(createInfo.imageFormat);
        m_swapchain = vkDevice.createSwapchainKHRUnique(createInfo);

        if (!m_swapchain)
        {
            RHI_LOG_FATAL(std::format(L"Failed to create SwapChain {}", getNameW()), RhiApi::Vulkan);
            // we need to wiat that all present work has to finish before destroying swapchian
            m_presentQueue.waitIdle();
            return false;
        }

        std::vector<vk::Image> images = vkDevice.getSwapchainImagesKHR(*m_swapchain);
        {
            using ImageStorage = std::variant<std::monostate, vk::UniqueImage, vk::Image>;

            m_textures.reserve(images.size());
            for (const auto& image : images)
            {
                auto& texture = m_textures.emplace_back(getDevice()).setWidth(getWidth()).setHeight(getHeight());
                if (!Texture::Private::build(texture, image, m_format))
                {
                    RHI_LOG_ERROR(std::format(L"Failed to build Swapchain {}", getNameW()), RhiApi::Vulkan);
                }
            }
        }

        auto& defferedQueue = Device::Private::getDeferredDeletionQueue(getDevice());
        // we need to wiat that all present work has to finish before destroying swapchian
        m_presentQueue.waitIdle();
        return createRenderTargets();
    }

    const RenderTargets& SwapChain::getCurrentRenderTargets() const
    {
        return m_renderTargets[m_imageIndex];
    }

    RenderTargets& SwapChain::getCurrentRenderTargets()
    {
        return m_renderTargets[m_imageIndex];
    }

    const Texture& SwapChain::getCurrentSwapChainTexture() const
    {
        return m_textures[m_imageIndex];
    }

    Texture& SwapChain::getCurrentSwapChainTexture()
    {
        return m_textures[m_imageIndex];
    }

    vk::Semaphore SwapChain::getNativeImageAvailableSemaphore() const
    {
        return m_synchronisations[getDevice().getRHI().getCurrentFrame()].imageAvailableSemaphore.get();
    }

    vk::Semaphore SwapChain::getNativeRenderFinishedSemaphore() const
    {
        return m_synchronisations[m_imageIndex].renderFinishedSemaphore.get();
    }

    vk::SurfaceFormatKHR SwapChain::getSurfaceFormat() const noexcept
    {
        vk::Format currentFormat = Private::toVulkan(m_format);

        for (const auto& availableFormat : m_swapChainSupportDetails.formats)
        {
            if (availableFormat.format == currentFormat &&
                availableFormat.colorSpace == vk::ColorSpaceKHR::eExtendedSrgbNonlinearEXT)
                return availableFormat;
        }

        for (const auto& availableFormat : m_swapChainSupportDetails.formats)
        {
            if (availableFormat.format == vk::Format::eB8G8R8A8Unorm &&
                availableFormat.colorSpace == vk::ColorSpaceKHR::eExtendedSrgbNonlinearEXT)
            {
                return availableFormat;
            }
        }

        return m_swapChainSupportDetails.formats[0];
    }

    vk::PresentModeKHR SwapChain::getPresentMode() const noexcept
    {
        for (const auto& presentMode : m_swapChainSupportDetails.presentModes)
        {
            if (getVsync() && presentMode == vk::PresentModeKHR::eMailbox)
                return presentMode;
        }

        return vk::PresentModeKHR::eFifo;
    }

    vk::Extent2D SwapChain::getExtent2D() const noexcept
    {
        const auto& capabilities = m_swapChainSupportDetails.capabilities;

        if (capabilities.currentExtent.width != std::numeric_limits<uint32_t>::max())
            return capabilities.currentExtent;

        vk::Extent2D extent{};

        extent.width = std::clamp(static_cast<uint32_t>(getWidth()), capabilities.minImageExtent.width,
                                  capabilities.maxImageExtent.width);

        extent.height = std::clamp(static_cast<uint32_t>(getHeight()), capabilities.minImageExtent.height,
                                   capabilities.maxImageExtent.height);

        return extent;
    }

    bool SwapChain::createRenderTargets()
    {
        const vk::Extent2D ext = getExtent2D();
        m_renderTargets.reserve(m_textures.size());

        for (size_t i = 0; i < m_textures.size(); ++i)
        {
            auto& renderTarget = m_renderTargets.emplace_back(getDevice());
            const bool build = renderTarget.setWidth(getWidth())
                                   .setHeight(getHeight())
                                   .setRenderPassDescriptor(&m_renderPassDescriptor)
                                   .setName(std::format("{} Swap Chain's RenderTargets {}", getName(), i))
                                   .bindColorAttachement(m_textures[i], 0)
                                   .build();

            if (!build)
            {
                RHI_LOG_ERROR(std::format(L"Failed to crate Framebuffer {}", i), RhiApi::Vulkan);
                return false;
            }
        }

        return true;
    }

    bool SwapChain::createSyncObjects()
    {
        m_synchronisations.resize(m_imageCount);

        vk::SemaphoreCreateInfo semaphoreCreateInfo{};
        vk::FenceCreateInfo fenceCreateInfo{};
        fenceCreateInfo.flags = vk::FenceCreateFlagBits::eSignaled;

        bool isOK = true;
        for (size_t i = 0; i < m_synchronisations.size(); i++)
        {
            Synchronisation& s = m_synchronisations[i];
            s.imageAvailableSemaphore = getDevice().getNativeDevice().createSemaphoreUnique(semaphoreCreateInfo);
            s.renderFinishedSemaphore = getDevice().getNativeDevice().createSemaphoreUnique(semaphoreCreateInfo);
            isOK &= s.imageAvailableSemaphore && s.renderFinishedSemaphore;
        }

        return isOK;
    }

} // TiRHI::Vulkan
