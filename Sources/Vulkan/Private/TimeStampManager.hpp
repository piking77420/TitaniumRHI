#ifndef TITANIUM_DIRECTX12_PRIVATE_VULKAN_TIME_STAMP_MANAGER_H
#define TITANIUM_DIRECTX12_PRIVATE_VULKAN_TIME_STAMP_MANAGER_H

#include <array>
#include <vector>
#include <Vulkan/Vulkan-Header.hpp>

namespace TiRHI::Vulkan::Private
{
    struct TimeStampContext
    {
        // result of query pool must be continous
        std::vector<uint64_t> timeStampResults;

        std::vector<size_t> openScopes;

        std::vector<TimeStamp> timeStamp;
    };

    // should be in the future queue class
    class TimeStampManager
    {
    public:

        bool build(vk::Device device, size_t frameInFlight, std::string_view baseName); 

        void beginFrame(vk::Device device, size_t currentFrame, float timeStampPeriod);

        void onNewTimeStamp(vk::CommandBuffer cmdBuffer, std::string_view name, size_t currentFrame);

        void onEndTimeStamp(vk::CommandBuffer cmdBuffer, size_t currentFrame);

        std::vector<TimeStamp> collect(size_t currentFrame) const;

    private:
        static constexpr uint32_t MaxTimeStampQueryCount = 1024;
       
        std::array<vk::UniqueQueryPool, MaxFramesInFlight> m_pools;

        std::array<TimeStampContext, MaxFramesInFlight> m_timeStampContexts;

        std::array<std::vector<TimeStamp>, MaxFramesInFlight> m_collectedTimeStamps;

        TimeStampContext& getRecordedContext(size_t currentFrame);

    };
} // namespace TiRHI::Vulkan::Private

#endif // TITANIUM_DIRECTX12_PRIVATE_VULKAN_TIME_STAMP_MANAGER_H