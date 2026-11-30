#ifndef TITANIUM_VULKAN_DEVICE_H
#define TITANIUM_VULKAN_DEVICE_H

#include <vector>
#include <Vulkan/Vulkan-Header.hpp>
#include <Titanium/RHI-BaseDevice.hpp>
#include <Titanium/RHI-Adapter.hpp>
#include <Private/DeviceQueueFamily.hpp>
#include <Private/DescriptorManager.hpp>
#include <Titanium/Private/DeferredDeletionQueue.hpp>

namespace TiRHI::Vulkan
{
    class Instance;
    class RHI;
    class Surface;
    class CommandList;
    class AcquiredFrame;

    // TODO PRIVATE HEADER
    struct TimeStampContext
    {
        vk::UniqueQueryPool queryPoolUnique;

        // result of query pool must be continous
        std::vector<uint64_t> timeStampResults;

        std::vector<TimeStamp> timeStamp;
    };

    struct TimeStampManager
    {
        std::array<TimeStampContext, MaxFramesInFlight> timeStampContexts;

        uint32_t lastUsedQuery = 0;
    };

    struct Allocator
    {
        VmaAllocator vmaAllocator = VK_NULL_HANDLE;

        Allocator() = default;
        ~Allocator()
        {
            if (vmaAllocator)
            {
                vmaDestroyAllocator(vmaAllocator);
                vmaAllocator = nullptr;
            }
        }
    };

    class Device : public BaseDevice<Device, RHI, AcquiredFrame, CommandList>
    {
    public:
        using _RHI = RHI;
        static constexpr TiRHI::RhiApi Api = RhiApi::Vulkan;

        Device() = delete;
        ~Device() = default;
        Device(const Device&) = delete;
        Device& operator=(const Device&) = delete;
        Device(Device&&) noexcept = default;
        Device& operator=(Device&& other) noexcept;
        Device(RHI& rhi);

        struct Private
        {
            static VmaAllocator& getAllocator(Device& device)
            {
                return device.m_vmaAllocator.vmaAllocator;
            }

            static TiRHI::Vulkan::Private::DescriporManager& getDescriptorManager(Device& device)
            {
                return device.m_descriporManager;
            }

            static uint64_t getNextSubmissionValue(const Device& device);

            static TiRHI::Private::DeferredDeletionQueue& getDeferredDeletionQueue(Device& device)
            {
                return device.m_deferredDeletionQueue;
            }

            static vk::CommandPool getDefaultCommandPool(Device& device)
            {
                return device.m_commandPool.get();
            }

            static TimeStampContext& getTimeStampContext(Device& device)
            {
                return device.m_timeStamp;
            }

            static const TimeStampContext& getTimeStampContext(const Device& device)
            {
                return device.m_timeStamp;
            }
        };

        bool build(Surface& surface, const std::span<const Adapter>& adapters, std::optional<size_t> index = {});

        void wait();

        void submitPresent(std::span<const SubmitPresentDesc> submitPresentDesc);

        void beginFrame();

        bool isValid() const
        {
            return m_device.get() != VK_NULL_HANDLE;
        }

        bool operator()() const
        {
            return isValid();
        }

        bool isSupportingCompute() const;

        vk::Device getNativeDevice() const noexcept
        {
            return m_device.get();
        }

        const Vulkan::Private::DeviceQueueProperties& getQueueProperties() const
        {
            return m_queueProperties;
        }

        vk::Queue getNativeGraphicQueue() const
        {
            return m_graphicQueue;
        }

        uint32_t getNativeGraphicQueueIndex() const
        {
            return m_graphicQueueIndex;
        }

        vk::Queue getNativePresentQueue() const
        {
            return m_presentQueue;
        }

        uint32_t getNativePresentQueueIndex() const
        {
            return m_presentQueueIndex;
        }

        vk::PhysicalDevice getNativePhysicalDevice() const
        {
            return m_physicalDevice;
        }

        vk::Fence getNativeInFlightFence() const;

        const VolkDeviceTable& getVolkTable() const
        {
            return m_dispatch;
        }

        uint64_t getElapsedTime() const;

    private:
        friend Private;

        vk::UniqueDevice m_device;

        vk::PhysicalDevice m_physicalDevice;

        Vulkan::Private::DeviceQueueProperties m_queueProperties;

        vk::Queue m_graphicQueue;

        uint32_t m_graphicQueueIndex = 0;

        vk::Queue m_presentQueue;

        uint32_t m_presentQueueIndex = 0;

        vk::UniqueCommandPool m_commandPool;

        struct Synchronisation
        {
            vk::UniqueFence inFlightFence;
        };

        std::vector<Synchronisation> m_synchronisations;

        struct TimeLine
        {
            vk::UniqueSemaphore timeLineSemaphore;
            uint64_t nextSubmissionValue = 0;
            std::array<uint64_t, MaxFramesInFlight> nextSubmissionValueFrames;
        } m_timeLine;

        VolkDeviceTable m_dispatch{};

        TiRHI::Vulkan::Private::DescriporManager m_descriporManager;

        Allocator m_vmaAllocator;

        TimeStampContext m_timeStamp;

        TiRHI::Private::DeferredDeletionQueue m_deferredDeletionQueue;

        bool checkExtensionToEnableValid(const Adapter& adapter, std::vector<AdapterFeatures>& finalFeatures);

        bool createDevice(vk::PhysicalDevice physicalDevice, vk::SurfaceKHR surface, const Adapter& adapter,
                          const std::vector<AdapterFeatures>& featuresToEnable);

        bool createSynchronisationPrimitives();

        bool initVolkTable();

        bool initVmaAllocator(Vulkan::Instance& instance);

        bool initCommandPool();

        bool initQueryPool();
    };

} // namespace TiRHI::Vulkan

#endif // TITANIUM_VULKAN_DEVICE_H
