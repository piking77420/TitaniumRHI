#ifndef TITANIUM_DIRECTX12_DEVICE_H
#define TITANIUM_DIRECTX12_DEVICE_H

#include <Titanium/API.hpp>
#include <span>

#include <Titanium/RHI-SpecialMembers.hpp>
#include <Titanium/RHI-Adapter.hpp>
#include <Titanium/RHI-BaseDevice.hpp>
#include <Titanium/Private/DeferredDeletionQueue.hpp>

#include <D3D12MemAlloc.h>
#include <DirectX12-Header.hpp>
#include <DirectX12/Private/DescriptorAllocator.hpp>
#include <DirectX12/Private/DescriptorManager.hpp>
#include <DirectX12/Private/MipMap.hpp>
#include <DirectX12/Private/TimeStampManager.hpp>

namespace TiRHI::DirectX12
{
    class RHI;
    class Factory;
    class CommandList;
    class Surface;
    class AcquiredFrame;

    class TITANIUM_API Device : public BaseDevice<Device, RHI, AcquiredFrame, CommandList>
    {
    public:
        static constexpr TiRHI::RhiApi Api = RhiApi::DirectX12;

        Device() = delete;
        ~Device();
        RHI_MOVE_ONLY(Device);
        Device(RHI& rhi);

        struct DrawIndirectSignatures
        {
            MComPtr<ID3D12CommandSignature> drawSignature;

            MComPtr<ID3D12CommandSignature> drawIndexedSignature;
        };

        struct Private
        {
            static DrawIndirectSignatures& getDrawIndirectSignatures(Device& device)
            {
                return device.m_drawIndirectSignatures;
            }

            static const DrawIndirectSignatures& getDrawSignatures(const Device& device)
            {
                return device.m_drawSignatures;
            }

            static DirectX12::Private::DescriptorAllocator& getDescriptorAllocatorRTV(Device& device)
            {
                return device.m_descriptorAllocatorRtv;
            }

            static DirectX12::Private::DescriptorAllocator& getDescriptorAllocatorDsv(Device& device)
            {
                return device.m_descriptorAllocatorDsv;
            }

            static DirectX12::Private::DescriptorAllocator& getCpuImageAllocator(Device& device)
            {
                return device.m_cpuImageAllocator;
            }

            static DirectX12::Private::DescriptorAllocator& getCpuSamplerAllocator(Device& device)
            {
                return device.m_cpuSamplerAllocator;
            }

            static DirectX12::Private::DescriptorAllocator& getDescriptorAllocatorSampler(Device& device)
            {
                return device.m_descriptorAllocatorSampler;
            }

            static DirectX12::Private::DescriptorAllocator& getDescriptorAllocatorCbvSrvUav(Device& device)
            {
                return device.m_descriptorAllocatorCbvSrvUav;
            }

            static const DirectX12::Private::DescriptorAllocator& getDescriptorAllocatorCbvSrvUav(const Device& device)
            {
                return device.m_descriptorAllocatorCbvSrvUav;
            }

            static DirectX12::Private::DescriptorManager& getDescriptorManager(Device& device)
            {
                return device.m_descritproManager;
            }

            static D3D12MA::Allocator& getAllocator(Device& device)
            {
                return *device.m_allocator.Get();
            }

            static DirectX12::Private::MipMapGeneratorResource& getMipMapGenerator(Device& device)
            {
                return device.m_mipGenerator;
            }

            static TiRHI::Private::DeferredDeletionQueue& getDeferredDeletionQueue(Device& device)
            {
                return device.m_deferredDeletionQueue;
            }
        };

        bool build(Surface& surface, const std::span<const Adapter>& adapters, std::optional<size_t> index = {});

        void wait();

        void submitPresent(std::span<const SubmitPresentDesc> submitPresentDesc);

        void beginFrame();

        bool isSupportingCompute() const;

        MComPtr<ID3D12Device> getNativeDevice() const
        {
            return m_device;
        }

        MComPtr<ID3D12CommandQueue> getNativeGraphicQueue()
        {
            return m_graphicsQueue;
        }

        const MComPtr<ID3D12CommandQueue>& getNativeGraphicQueue() const
        {
            return m_graphicsQueue;
        }

        bool isValid() const
        {
            return m_device;
        }

        bool operator()() const
        {
            return isValid();
        }

    private:
        friend Private;

        MComPtr<ID3D12Device> m_device;

        DWORD VLayerCallbackCookie = 0;

        MComPtr<ID3D12CommandQueue> m_graphicsQueue;

        struct Synchronization
        {
            HANDLE waitFenceEvent;
            MComPtr<ID3D12Fence> waitFence;
            UINT64 waitFenceValue = 1u;

            HANDLE frameFenceEvent = nullptr;
            MComPtr<ID3D12Fence> frameFence;
            std::vector<UINT64> frameFenceValue{0u};
            UINT64 nextFrameFenceValue = 0;

        } m_synchronization;

        MComPtr<D3D12MA::Allocator> m_allocator;

        DirectX12::Private::DescriptorAllocator m_descriptorAllocatorRtv;

        // We have Cpu allocator because Microsoft requires the source of CopyDescriptorsSimple()
        // to be none shader visiable
        // https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12device-copydescriptorssimple
        DirectX12::Private::DescriptorAllocator m_cpuImageAllocator;

        DirectX12::Private::DescriptorAllocator m_cpuSamplerAllocator;

        ///

        DirectX12::Private::DescriptorAllocator m_descriptorAllocatorSampler;

        DirectX12::Private::DescriptorAllocator m_descriptorAllocatorCbvSrvUav;

        DirectX12::Private::DescriptorAllocator m_descriptorAllocatorDsv;

        DirectX12::Private::DescriptorManager m_descritproManager;

        DirectX12::Private::MipMapGeneratorResource m_mipGenerator;

        TiRHI::Private::DeferredDeletionQueue m_deferredDeletionQueue;

        DrawIndirectSignatures m_drawIndirectSignatures;
        DrawIndirectSignatures m_drawSignatures;

        bool createDevice(const MComPtr<IDXGIAdapter1>& adapter1);

        // handle one queu for now
        bool createUniqueQueue();

        bool createSynchronisation();

        bool queryOptions();

        bool initDescriptorAllocator();

        bool initMemoryAllocator(const MComPtr<IDXGIAdapter1>& adapter);

        bool initDrawIndirect();
    };
} // namespace TiRHI::DirectX12

#endif // TITANIUM_DIRECTX12_DEVICE_H
