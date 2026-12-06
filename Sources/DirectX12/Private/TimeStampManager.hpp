#ifndef TITANIUM_DIRECTX12_PRIVATE_TIME_STAMP_MANAGER_H
#define TITANIUM_DIRECTX12_PRIVATE_TIME_STAMP_MANAGER_H

#include <cstddef>
#include <string_view>
#include <vector>
#include <DirectX12/DirectX12-Header.hpp>
#include <Titanium/RHITypes.hpp>
#include <Titanium/Private/BaseTimeStampManager.hpp>

namespace TiRHI::DirectX12
{
    class Device;
    class CommandList;
} // namespace TiRHI::DirectX12

namespace TiRHI::DirectX12::Private
{
    class TimeStampManager : public TiRHI::Private::BaseTimeStampManager<TimeStampManager, CommandList, Device>
    {
    public:
        static constexpr TiRHI::RhiApi Api = TiRHI::RhiApi::DirectX12;

        explicit TimeStampManager(CommandList& commandList);

        bool buildImpl();

        void beginFrameImpl();

        void onNewTimeStampImpl(std::string_view name);

        void onEndTimeStampImpl();

        void resolveImpl();

    private:
        struct FrameContext
        {
            MComPtr<ID3D12QueryHeap> queryHeaps;
            MComPtr<ID3D12Resource> readBackBuffer;
        };
        std::array<FrameContext, MaxFramesInFlight> m_frameContext;
        UINT64 m_timestampFrequency = 0;
        std::vector<uint64_t> m_queryResults;
    };
} // namespace TiRHI::DirectX12::Private

#endif // TITANIUM_DIRECTX12_PRIVATE_TIME_STAMP_MANAGER_H
