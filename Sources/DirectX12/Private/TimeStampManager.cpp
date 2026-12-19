#include <DirectX12/Private/TimeStampManager.hpp>
#include <Titanium/Log.hpp>

#include <DirectX12/DirectX12-RHI.hpp>
#include <DirectX12/DirectX12-Device.hpp>
#include <DirectX12/DirectX12-CommandList.hpp>

#include <cstring>
#include <format>
#include <limits>
#include <string>
#include <utility>

namespace TiRHI::DirectX12::Private
{
    TimeStampManager::TimeStampManager(CommandList& commandList)
        : TiRHI::Private::BaseTimeStampManager<TimeStampManager, CommandList, Device>(commandList)
    {
    }

    bool TimeStampManager::buildImpl()
    {
        ID3D12Device* device = getDevice().getNativeDevice().Get();
        if (!device)
            return false;

        // TODO late the queu should be ref in the cmdlist
        ID3D12CommandQueue* queue = getDevice().getNativeGraphicQueue().Get();
        if (!queue)
            return false;

        const HRESULT frequencyResult = queue->GetTimestampFrequency(&m_timestampFrequency);
        if (FAILED(frequencyResult) || m_timestampFrequency == 0)
        {
            RHI_LOG_ERROR(std::format(L"Failed to get timestamp frequency: {}", frequencyResult), RhiApi::DirectX12);
            return false;
        }

        D3D12_QUERY_HEAP_DESC queryHeapDesc{};
        queryHeapDesc.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
        queryHeapDesc.Count = MaxTimeStampQueryCount;

        D3D12_HEAP_PROPERTIES heapProperties{};
        heapProperties.Type = D3D12_HEAP_TYPE_READBACK;
        heapProperties.CreationNodeMask = 1;
        heapProperties.VisibleNodeMask = 1;

        D3D12_RESOURCE_DESC readbackDesc{};
        readbackDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        readbackDesc.Width = sizeof(uint64_t) * MaxTimeStampQueryCount;
        readbackDesc.Height = 1;
        readbackDesc.DepthOrArraySize = 1;
        readbackDesc.MipLevels = 1;
        readbackDesc.SampleDesc.Count = 1;
        readbackDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

        for (size_t frame = 0; frame < getRHI().getFrameInFlight(); ++frame)
        {
            HRESULT result =
                device->CreateQueryHeap(&queryHeapDesc, IID_PPV_ARGS(m_frameContext[frame].queryHeaps.GetAddressOf()));
            if (FAILED(result))
            {
                RHI_LOG_ERROR(std::format(L"Failed to create timestamp query heap: {}", result), RhiApi::DirectX12);
                return false;
            }

            result = device->CreateCommittedResource(&heapProperties, D3D12_HEAP_FLAG_NONE, &readbackDesc,
                                                     D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                     IID_PPV_ARGS(m_frameContext[frame].readBackBuffer.GetAddressOf()));
            if (FAILED(result))
            {
                RHI_LOG_ERROR(std::format(L"Failed to create timestamp readback buffer: {}", result),
                              RhiApi::DirectX12);
                return false;
            }

            const std::wstring name = getNameW() + L" [" + std::to_wstring(frame) + L"]";
            m_frameContext[frame].queryHeaps->SetName((name + L" Query Heap").c_str());
            m_frameContext[frame].readBackBuffer->SetName((name + L" Readback Buffer").c_str());
        }

        return true;
    }

    void TimeStampManager::beginFrameImpl()
    {
        const size_t currentFrame = getRHI().getCurrentFrameSlot();
        auto& recorded = getRecordedTimeStampContext();
        auto& collected = m_collectedTimeStamps[currentFrame];
        collected.clear();

        if (recorded.queryCount != 0 && recorded.resolvedQueryCount == recorded.queryCount)
        {
            auto& context = m_frameContext[currentFrame];
            m_queryResults.clear();
            m_queryResults.resize(recorded.queryCount);
            const D3D12_RANGE readRange{0, sizeof(uint64_t) * recorded.queryCount};
            void* mappedData = nullptr;
            const HRESULT result = context.readBackBuffer->Map(0, &readRange, &mappedData);
            if (FAILED(result))
            {
                RHI_LOG_ERROR(std::format(L"Failed to map timestamp readback buffer: {}", result), RhiApi::DirectX12);
            }
            else
            {
                std::memcpy(m_queryResults.data(), mappedData, readRange.End);
                const D3D12_RANGE noWriteRange{0, 0};
                context.readBackBuffer->Unmap(0, &noWriteRange);

                collected.reserve(recorded.timeStamps.size());
                for (size_t i = 0; i < recorded.timeStamps.size(); ++i)
                {
                    if (!recorded.complete[i])
                        continue;

                    TimeStamp stamp = recorded.timeStamps[i];
                    stamp.start = m_queryResults[i * 2];
                    stamp.end = m_queryResults[i * 2 + 1];
                    if (stamp.end < stamp.start)
                    {
                        RHI_LOG_ERROR(L"Timestamp end precedes its start", RhiApi::DirectX12);
                        continue;
                    }

                    stamp.elapsed = stamp.end - stamp.start;
                    stamp.timeInNanoSecond =
                        static_cast<float>(static_cast<double>(stamp.elapsed) * 1.0e9 / m_timestampFrequency);
                    collected.emplace_back(std::move(stamp));
                }
            }
        }
        else if (recorded.queryCount != 0)
        {
            RHI_LOG_ERROR(L"Timestamp queries were not fully resolved before frame reuse", RhiApi::DirectX12);
        }
    }

    void TimeStampManager::onNewTimeStampImpl(std::string_view name)
    {
        ID3D12GraphicsCommandList1* cmdList = getCommandList().getCommandListNative();
        if (!cmdList)
        {
            RHI_LOG_ERROR(L"Cannot record timestamp without an active command list", RhiApi::DirectX12);
            return;
        }

        const std::optional<size_t> index = startTimeStamp(name);
        if (!index)
            return;

        cmdList->EndQuery(m_frameContext[getRHI().getCurrentFrameSlot()].queryHeaps.Get(), D3D12_QUERY_TYPE_TIMESTAMP,
                          static_cast<UINT>(*index));
    }

    void TimeStampManager::onEndTimeStampImpl()
    {
        const std::optional<size_t> index = stopTimeStamp();
        if (!index)
            return;

        ID3D12GraphicsCommandList1* cmdList = getCommandList().getCommandListNative();
        if (!cmdList)
        {
            RHI_LOG_ERROR(L"Cannot record timestamp without an active command list", RhiApi::DirectX12);
            return;
        }

        cmdList->EndQuery(m_frameContext[getRHI().getCurrentFrameSlot()].queryHeaps.Get(), D3D12_QUERY_TYPE_TIMESTAMP,
                          static_cast<UINT>(*index));
    }

    void TimeStampManager::resolveImpl()
    {
        auto& recorded = getRecordedTimeStampContext();
        if (recorded.queryCount == recorded.resolvedQueryCount)
            return;

        if (!recorded.openScopes.empty())
        {
            RHI_LOG_ERROR(L"Timestamp scope is still open when closing the command list", RhiApi::DirectX12);
            return;
        }

        ID3D12GraphicsCommandList1* cmdList = getCommandList().getCommandListNative();
        if (!cmdList)
            return;

        auto& context = m_frameContext[getRHI().getCurrentFrameSlot()];
        const UINT queryCount = static_cast<UINT>(recorded.queryCount - recorded.resolvedQueryCount);
        const UINT64 destinationOffset = sizeof(uint64_t) * recorded.resolvedQueryCount;
        const UINT firstQuery = static_cast<UINT>(recorded.resolvedQueryCount);
        cmdList->ResolveQueryData(context.queryHeaps.Get(), D3D12_QUERY_TYPE_TIMESTAMP, firstQuery, queryCount,
                                  context.readBackBuffer.Get(), destinationOffset);
        recorded.resolvedQueryCount = recorded.queryCount;
    }

} // namespace TiRHI::DirectX12::Private
