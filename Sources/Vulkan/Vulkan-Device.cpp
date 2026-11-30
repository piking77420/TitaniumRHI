#include <Vulkan-Device.hpp>

#include <string>
#include <Titanium/Log.hpp>
#include <Vulkan-Instance.hpp>
#include <Vulkan/Vulkan-RHI.hpp>
#include <Vulkan-Header.hpp>
#include <Vulkan/Vulkan-Surface.hpp>
#include <Vulkan/Vulkan-SwapChain.hpp>
#include <Vulkan/Vulkan-CommandList.hpp>
#include <vulkan/Vulkan-AcquiredFrame.hpp>

// #define VMA_STATIC_VULKAN_FUNCTIONS 0
// #define VMA_DYNAMIC_VULKAN_FUNCTIONS 1 for volk

#define VMA_IMPLEMENTATION
#include <vma/vk_mem_alloc.h>

namespace TiRHI::Vulkan
{
    std::vector<const char*> getDeviceVkExtensionName(const std::span<const AdapterFeatures>& features,
                                                      vk::PhysicalDeviceFeatures& vkPhysicalDeviceFetures)
    {
        std::vector<const char*> out;

        const auto addUnique = [&out](const char* extension)
        {
            if (std::ranges::find(out, extension) == out.end())
                out.push_back(extension);
        };

        addUnique(VK_KHR_SWAPCHAIN_EXTENSION_NAME); // requires

        for (const AdapterFeatures feature : features)
        {
            switch (feature)
            {
            case AdapterFeatures::DrawIndirect:
                addUnique(VK_KHR_DRAW_INDIRECT_COUNT_EXTENSION_NAME);
                vkPhysicalDeviceFetures.multiDrawIndirect = true;
                vkPhysicalDeviceFetures.drawIndirectFirstInstance = true;
                break;
            case AdapterFeatures::RayQuery:
                addUnique(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME);
                addUnique(VK_KHR_RAY_QUERY_EXTENSION_NAME);
                addUnique(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
                break;

            case AdapterFeatures::RayTracingPipeline:
                addUnique(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME);
                addUnique(VK_KHR_RAY_TRACING_PIPELINE_EXTENSION_NAME);
                addUnique(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
                break;

            case AdapterFeatures::MeshShader:
                addUnique(VK_EXT_MESH_SHADER_EXTENSION_NAME);
                break;
            default:
                RHI_LOG_FATAL(L"Unkow features", RhiApi::Vulkan);
                break;
            }
        }

        return out;
    }

    Device::Device(RHI& rhi)
        : BaseDevice(rhi)
    {
    }

    bool Device::build(Surface& surface, const std::span<const Adapter>& adapters, std::optional<size_t> index)
    {
        onBuild(adapters, index);
        const std::vector<vk::PhysicalDevice> nativePhysicalDevice =
            getRHI().getNativeInstance().enumeratePhysicalDevices();
        if (m_adapterIndex >= nativePhysicalDevice.size())
            return false;

        assert(adapters.size() == nativePhysicalDevice.size());
        std::vector<AdapterFeatures> finalFeatures;
        m_adapter = adapters[m_adapterIndex];
        // clang-format off
        return checkExtensionToEnableValid(adapters[m_adapterIndex], finalFeatures) &&
               createDevice(nativePhysicalDevice[m_adapterIndex], surface.getSurfaceNative(), adapters[m_adapterIndex], finalFeatures) &&
               initVolkTable() && 
               createSynchronisationPrimitives() && 
               initVmaAllocator(getRHI().getInstance()) && 
               initCommandPool() && 
               initQueryPool();
        // clang-format on
    }

    void Device::wait()
    {
        m_dispatch.vkDeviceWaitIdle(static_cast<VkDevice>(m_device.get()));
    }

    void Device::submitPresent(std::span<const SubmitPresentDesc> submitPresentDesc)
    {
        if (submitPresentDesc.empty())
            return;

        // TODO: Give each window its own frame slots and submission fences.
        // A single shared frame fence couples all windows' progress.
        // Schedule rendering and presentation independently so the debug window
        // can update without waiting for the main renderer's frame.

        struct SubmissionStorage
        {
            std::vector<vk::Semaphore> waitSemaphores;
            std::vector<vk::PipelineStageFlags> waitStages;
            std::vector<vk::CommandBuffer> commandBuffers;
            std::vector<vk::Semaphore> signalSemaphores;
        };

        std::vector<SubmissionStorage> storage(submitPresentDesc.size());
        std::vector<vk::SubmitInfo> submitInfos(submitPresentDesc.size());

        std::vector<vk::Semaphore> presentWaitSemaphores;
        std::vector<vk::SwapchainKHR> swapChains;
        std::vector<uint32_t> swapImageIndices;

        for (size_t i = 0; i < submitPresentDesc.size(); ++i)
        {
            const auto& desc = submitPresentDesc[i];
            auto& data = storage[i];

            if (desc.commandList)
                data.commandBuffers.push_back(desc.commandList->getcurrentFrameCmb());

            for (const auto& frame : desc.acquireFrames)
            {
                data.waitSemaphores.push_back(frame.getImageAvailableSemaphore());

                data.waitStages.push_back(vk::PipelineStageFlagBits::eColorAttachmentOutput);

                const auto renderFinished = frame.getRenderFinishSemaphore();
                data.signalSemaphores.push_back(renderFinished);

                presentWaitSemaphores.push_back(renderFinished);
                swapChains.push_back(frame.getSwapChain());
                swapImageIndices.push_back(frame.getSwapChainImageIndex());
            }

            submitInfos[i]
                .setWaitSemaphores(data.waitSemaphores)
                .setWaitDstStageMask(data.waitStages)
                .setCommandBuffers(data.commandBuffers)
                .setSignalSemaphores(data.signalSemaphores);
        }

        // https://vulkan.lunarg.com/doc/view/1.4.350.0/windows/antora/tutorial/latest/Synchronization/Frame_in_Flight/03_resource_lifetimes.html
        const uint64_t submissionValue = ++m_timeLine.nextSubmissionValue;
        const vk::Semaphore semaphore = m_timeLine.timeLineSemaphore.get();
        auto& last = storage.back();
        last.signalSemaphores.push_back(semaphore);

        // One value per signal semaphore; binary semaphore values are ignored.
        std::vector<uint64_t> signalValues(last.signalSemaphores.size(), 0);
        signalValues.back() = submissionValue;

        vk::TimelineSemaphoreSubmitInfo timelineInfo{};
        timelineInfo.setSignalSemaphoreValues(signalValues);
        submitInfos.back().setSignalSemaphores(last.signalSemaphores).setPNext(&timelineInfo);

        // reset fence
        {
            std::array fences = {getNativeInFlightFence()};
            const VkFence* vkFences = reinterpret_cast<const VkFence*>(fences.data());
            const uint32_t fencesCount = static_cast<uint32_t>(fences.size());
            m_dispatch.vkResetFences(m_device.get(), fencesCount, vkFences);
        }
        getNativeGraphicQueue().submit(submitInfos, getNativeInFlightFence());
        for (const SubmitPresentDesc& submitPresentDesc : submitPresentDesc)
        {
            if (submitPresentDesc.commandList)
                submitPresentDesc.commandList->markResourceFrame(submissionValue);
        }
        m_timeLine.nextSubmissionValueFrames[getRHI().getCurrentFrame()] = submissionValue;

        if (!swapChains.empty())
        {
            vk::PresentInfoKHR presentInfo{};
            presentInfo.setWaitSemaphores(presentWaitSemaphores)
                .setSwapchains(swapChains)
                .setImageIndices(swapImageIndices)
                .setPResults(nullptr);

            const vk::Result result = m_presentQueue.presentKHR(presentInfo);
            VulkanCheckErrorStatus(result);
        }
    }

    void Device::beginFrame()
    {
        std::array fences = {getNativeInFlightFence()};
        const VkFence* vkFences = reinterpret_cast<const VkFence*>(fences.data());
        const uint32_t fencesCount = static_cast<uint32_t>(fences.size());

        m_dispatch.vkWaitForFences(m_device.get(), fencesCount, vkFences, vk::True,
                                   std::numeric_limits<uint64_t>::max());

        
        const uint64_t completed = m_device->getSemaphoreCounterValue(m_timeLine.timeLineSemaphore.get());
        m_deferredDeletionQueue.collect(completed);

        const size_t frameIndex = getRHI().getCurrentFrame();
        if (getRHI().getUseTimeStamp())
        {
            // We want the actual frame index and not the previous index
            // because we want the latest render frame so it's actually the current index
            // the previous one is index is actually the last recorded ! not render 
            const uint64_t submissionValue = m_timeLine.nextSubmissionValueFrames[frameIndex];
            auto& results = m_timeStamp.timeStampResults[frameIndex];
            const vk::QueryPool pool = m_timeStamp.timeStampQueryPoolUnique[frameIndex].get();

            // The frame slot must no longer be used by the GPU.
            assert(submissionValue <= completed);
            if (pool)
            {
                if (submissionValue != 0 && !results.empty())
                {
                    const size_t resultSize = results.size();
                    const size_t typeSize = sizeof(uint64_t);
                    const vk::Result result = static_cast<vk::Result>(getVolkTable().vkGetQueryPoolResults(
                        static_cast<VkDevice>(m_device.get()), pool, 0, static_cast<uint32_t>(resultSize),
                        typeSize * resultSize, results.data(), typeSize, VK_QUERY_RESULT_64_BIT));

                    if (result == vk::Result::eSuccess)
                    {
                        const uint64_t elapsed = results[m_timeStamp.endFrameQuery[frameIndex]] -
                                                 results[m_timeStamp.startFrameQuery[frameIndex]];

                        const double period = getSourceAdapter(getRHI()).getProperties().limits.timeStampPeriod;

                        m_timeStamp.lastElapsedNanoseconds =
                            static_cast<uint64_t>(static_cast<double>(elapsed) * period);
                    }
                    else if (result != vk::Result::eNotReady)
                    {
                        VulkanCheckErrorStatus(result);
                    }
                }

                m_device->resetQueryPool(pool, 0, MaxTimeStampQueryCount);
            }

            results.clear();
            m_timeStamp.lastUsedQuery = 0;
        }
    }

    bool Device::isSupportingCompute() const
    {
        for (const auto& queueProperties : m_queueProperties.getQueuProperties())
        {
            if (queueProperties.compute)
                return true;
        }

        return false;
    }

    bool Device::checkExtensionToEnableValid(const Adapter& adapter, std::vector<AdapterFeatures>& finalFeatures)
    {
        const std::span<const AdapterFeatures> requested = getFeaturesEnable();
        const std::span<const AdapterFeatures> supported = adapter.getFeatures();

        bool allSupported = true;

        for (const AdapterFeatures feature : requested)
        {
            const bool isSupported = std::ranges::find(supported, feature) != supported.end();

            if (isSupported)
            {
                finalFeatures.push_back(feature);
            }
            else
            {
                allSupported = false;

                RHI_LOG_WARNING(std::format(L"Requested feature '{}' is not supported by adapter '{}'",
                                            toWString(feature), adapter.getNameW()),
                                RhiApi::Vulkan);
            }
        }

        return allSupported;
    }

    bool Device::createDevice(vk::PhysicalDevice physicalDevice, vk::SurfaceKHR surface, const Adapter& adapter,
                              const std::vector<AdapterFeatures>& featuresToEnable)
    {
        m_physicalDevice = physicalDevice;
        m_queueProperties = Vulkan::Private::DeviceQueueProperties(physicalDevice, surface);
        auto properties = m_queueProperties.getQueuProperties();

        size_t allPropertiesQueuIndex = std::numeric_limits<size_t>::max();

        for (const auto& queueProp : properties)
        {
            if (queueProp.graphic && queueProp.compute && queueProp.present && queueProp.transfer)
            {
                allPropertiesQueuIndex = queueProp.index;
                break;
            }
        }

        if (allPropertiesQueuIndex == std::numeric_limits<size_t>::max())
        {
            RHI_LOG_ERROR(L"Failed to find an valid queue", RhiApi::Vulkan);
            return false;
        }

        std::vector<vk::DeviceQueueCreateInfo> queueCreateInfo = {};
        std::array<float, 1> queuePriority = {1.f};
        queueCreateInfo.resize(1);

        for (uint32_t i = 0; i < 1; i++)
        {
            queueCreateInfo[i].sType = vk::StructureType::eDeviceQueueCreateInfo;
            queueCreateInfo[i].queueFamilyIndex = allPropertiesQueuIndex;
            queueCreateInfo[i].queueCount = 1;
            queueCreateInfo[i].pQueuePriorities = queuePriority.data();
        }

        // mandatory featurs
        vk::PhysicalDeviceFeatures enabledFeatures{};

        vk::PhysicalDeviceVulkan12Features features12{};
        features12.hostQueryReset = getRHI().getUseTimeStamp();
        features12.timelineSemaphore = vk::True;

        std::vector<const char*> deviceExtensions = getDeviceVkExtensionName(featuresToEnable, enabledFeatures);
        features12.drawIndirectCount = enabledFeatures.multiDrawIndirect; // dont touch

        vk::DeviceCreateInfo deviceCreateInfo{};
        deviceCreateInfo.pNext = &features12;
        deviceCreateInfo.pQueueCreateInfos = queueCreateInfo.data();
        deviceCreateInfo.queueCreateInfoCount = static_cast<uint32_t>(queueCreateInfo.size());

        deviceCreateInfo.pEnabledFeatures = &enabledFeatures;
        deviceCreateInfo.enabledExtensionCount = static_cast<uint32_t>(deviceExtensions.size());
        deviceCreateInfo.ppEnabledExtensionNames = deviceExtensions.data();

        m_device = physicalDevice.createDeviceUnique(deviceCreateInfo);
        onCreateDeviceSuccess(adapter, m_device.get() != VK_NULL_HANDLE);
        m_graphicQueue = m_device->getQueue(allPropertiesQueuIndex, 0);
        m_graphicQueueIndex = allPropertiesQueuIndex;
        m_presentQueue = m_graphicQueue;
        m_presentQueueIndex = m_graphicQueueIndex;

        return m_device && m_graphicQueue && m_presentQueue;
    }

    bool Device::createSynchronisationPrimitives()
    {
        m_synchronisations.resize(getRHI().getFrameInFlight());
        vk::FenceCreateInfo fenceCreateInfo{};
        fenceCreateInfo.flags = vk::FenceCreateFlagBits::eSignaled;

        bool isOk = true;
        for (size_t i = 0; i < m_synchronisations.size(); i++)
        {
            Synchronisation& s = m_synchronisations[i];
            s.inFlightFence = m_device->createFenceUnique(fenceCreateInfo);
            isOk &= s.inFlightFence.get() != VK_NULL_HANDLE;
        }

        //
        vk::SemaphoreTypeCreateInfo typeInfo{};
        typeInfo.setSemaphoreType(vk::SemaphoreType::eTimeline).setInitialValue(0);

        vk::SemaphoreCreateInfo createInfo{};
        createInfo.setPNext(&typeInfo);
        m_timeLine.timeLineSemaphore = m_device->createSemaphoreUnique(createInfo);
        m_timeLine.nextSubmissionValueFrames.fill(0);

        return isOk && m_timeLine.timeLineSemaphore;
    }

    vk::Fence Device::getNativeInFlightFence() const
    {
        return *m_synchronisations[getRHI().getCurrentFrame()].inFlightFence;
    }

    bool Device::initVolkTable()
    {
        if (!m_device)
            return false;

        volkLoadDeviceTable(&m_dispatch, m_device.get());

        return true;
    }

    bool Device::initVmaAllocator(Vulkan::Instance& instance)
    {
        VmaAllocatorCreateInfo createInfo{};

        createInfo.instance = static_cast<VkInstance>(instance.getInstance());
        createInfo.physicalDevice = static_cast<VkPhysicalDevice>(m_physicalDevice);
        createInfo.device = static_cast<VkDevice>(m_device.get());

        // Must match your enabled/supported Vulkan API version.
        createInfo.vulkanApiVersion = instance.getApiVersion();

        VmaVulkanFunctions functions{};
        functions.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
        functions.vkGetDeviceProcAddr = vkGetDeviceProcAddr;

        createInfo.pVulkanFunctions = &functions;

        VkResult result = vmaCreateAllocator(&createInfo, &m_vmaAllocator.vmaAllocator);

        if (result != VK_SUCCESS)
        {
            RHI_LOG_FATAL(L"Failed to create vma allocator", RhiApi::Vulkan);
            return false;
        }

        return true;
    }

    bool Device::initCommandPool()
    {
        vk::CommandPoolCreateInfo vkCommandPoolCreateInfo{};
        vkCommandPoolCreateInfo.sType = vk::StructureType::eCommandPoolCreateInfo;
        vkCommandPoolCreateInfo.flags = vk::CommandPoolCreateFlagBits::eResetCommandBuffer;
        vkCommandPoolCreateInfo.queueFamilyIndex = getNativeGraphicQueueIndex();

        vk::Device vkDevice = getNativeDevice();

        m_commandPool = vkDevice.createCommandPoolUnique(vkCommandPoolCreateInfo);

        return m_commandPool.get();
    }

    bool Device::initQueryPool()
    {
        if (!getRHI().getUseTimeStamp())
        {
            return true;
        }

        vk::QueryPoolCreateInfo vkQueryPoolCreateInfo = {};
        vkQueryPoolCreateInfo.setQueryType(vk::QueryType::eTimestamp).setQueryCount(MaxTimeStampQueryCount);

        for (size_t i = 0; i < getRHI().getFrameInFlight(); i++)
        {
            auto& pool = m_timeStamp.timeStampQueryPoolUnique.emplace_back(
                m_device->createQueryPoolUnique(vkQueryPoolCreateInfo));
            if (!pool)
                return false;

           m_device->resetQueryPool(pool.get(), 0, MaxTimeStampQueryCount);

            vk::DebugUtilsObjectNameInfoEXT nameInfo{};
            const std::string name = std::string("timeStampQueryPool ") + std::to_string(i);
            nameInfo.objectType = vk::ObjectType::eQueryPool;
            nameInfo.objectHandle =
                reinterpret_cast<uint64_t>(static_cast<VkQueryPool>(m_timeStamp.timeStampQueryPoolUnique[i].get()));
            nameInfo.pObjectName = name.data();

           getNativeDevice().setDebugUtilsObjectNameEXT(nameInfo);
        }

        return true;
    }

    uint64_t Device::getElapsedTime() const
    {
        return m_timeStamp.lastElapsedNanoseconds;
    }

    uint64_t Device::Private::getNextSubmissionValue(const Device& device)
    {
        const size_t currentFrame = device.getRHI().getCurrentFrame();

        return device.m_timeLine.nextSubmissionValueFrames[currentFrame];
    }


} // namespace TiRHI::Vulkan
