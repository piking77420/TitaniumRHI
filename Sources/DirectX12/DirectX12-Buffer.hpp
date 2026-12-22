#ifndef TITANIUM_DIRECTX12_BUFFER_H
#define TITANIUM_DIRECTX12_BUFFER_H

#include <Titanium/API.hpp>
#include <D3D12MemAlloc.h>

#include <Titanium/RHI-SpecialMembers.hpp>
#include <Titanium/RHI-BaseBuffer.hpp>
#include <DirectX12/DirectX12-Header.hpp>
#include <DirectX12/Private/DescriptorAllocator.hpp>
#include <Titanium/Private/FrameTracked.hpp>

namespace TiRHI::DirectX12
{
    class RHI;
    class Device;

    class TITANIUM_API Buffer : public BaseBuffer<Buffer, Device>
    {
    public:
        static constexpr TiRHI::RhiApi Api = RhiApi::DirectX12;

        Buffer() = delete;
        ~Buffer();
        Buffer(Buffer&& other) noexcept;
        Buffer& operator=(Buffer&& other) noexcept;
        Buffer(Device& device)
            : BaseBuffer(device)
        {
        }

        bool build();

        bool isValid() const
        {
            return m_allocatedBuffer.allocation;
        }

        bool isInvalid() const
        {
            return !isValid();
        }

        operator bool() const
        {
            return isValid();
        }

        std::byte* beginDynamicUpdate();

        void endDynamicUpdate();

        ID3D12Resource* getNativeBufferFrame();

        bool createView(BufferUsage type, BufferRange range, size_t slot, D3D12_CPU_DESCRIPTOR_HANDLE destination);

        Buffer& setLastFrameUsed(uint64_t value);

    private:
        struct AllocatedBuffer : public TiRHI::Private::FrameTracked<AllocatedBuffer>
        {
            MComPtr<D3D12MA::Allocation> allocation;
        };

        AllocatedBuffer m_allocatedBuffer;

        void destroy();
    };
} // namespace TiRHI::DirectX12

#endif // TITANIUM_DIRECTX12_BUFFER_H
