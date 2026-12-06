#ifndef TITANIUM_DIRECTX12_PRIVATE_VULKAN_TIME_STAMP_MANAGER_H
#define TITANIUM_DIRECTX12_PRIVATE_VULKAN_TIME_STAMP_MANAGER_H

#include <array>
#include <vector>
#include <Titanium/Private/BaseTimeStampManager.hpp>
#include <Vulkan/Vulkan-Header.hpp>

namespace TiRHI::Vulkan
{
    class CommandList;
    class Device;
}

namespace TiRHI::Vulkan::Private
{
    class TimeStampManager : public TiRHI::Private::BaseTimeStampManager<TimeStampManager, CommandList, Device>
    {
    public:
        static constexpr TiRHI::RhiApi Api = RhiApi::Vulkan;

        TimeStampManager() = delete;
        ~TimeStampManager() = default;
        TimeStampManager(CommandList& cmdList);

        bool buildImpl();

        void beginFrameImpl();

        void onNewTimeStampImpl(std::string_view name);

        void onEndTimeStampImpl();

        void resolveImpl();

    private:
        std::array<vk::UniqueQueryPool, MaxFramesInFlight> m_pools;

        float m_timeStampPeriod = 0.0f;

        std::vector<uint64_t> m_queryResults;
    };
} // namespace TiRHI::Vulkan::Private

#endif // TITANIUM_DIRECTX12_PRIVATE_VULKAN_TIME_STAMP_MANAGER_H
