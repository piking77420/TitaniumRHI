#include <DirectX12/DirectX12-Buffer.hpp>
#include <DirectX12/DirectX12-Device.hpp>
#include <DirectX12/DirectX12-RHI.hpp>

namespace TiRHI::DirectX12
{
    Buffer ::~Buffer()
    {
        destroy();
    };

    Buffer::Buffer(Buffer&& other) noexcept
        : BaseBuffer(std::move(other))
        , m_allocatedBuffer(std::exchange(other.m_allocatedBuffer, {}))
    {
    }

    Buffer& Buffer::operator=(Buffer&& other) noexcept
    {
        if (this == &other)
            return *this;

        destroy();
        BaseBuffer::operator=(std::move(other));
        m_allocatedBuffer = std::exchange(other.m_allocatedBuffer, {});

        return *this;
    }

    bool Buffer::build()
    {
        if (getSize() == 0 || getUsage() == BufferUsage::None)
            return false;

        D3D12MA::Allocator& allocator = Device::Private::getAllocator(getDevice());

        D3D12MA::ALLOCATION_DESC allocDesc{};

        D3D12_RESOURCE_STATES initialState = D3D12_RESOURCE_STATE_COMMON;

        const bool isDynamic = getUpdateMode() == BufferUpdateMode::Dynamic;

        if (isDynamic)
        {
            allocDesc.HeapType = D3D12_HEAP_TYPE_UPLOAD;
            initialState = D3D12_RESOURCE_STATE_GENERIC_READ;
        }
        else
        {
            allocDesc.HeapType = D3D12_HEAP_TYPE_DEFAULT;
            initialState = D3D12_RESOURCE_STATE_COMMON;
        }

        const UINT64 rhiSize = static_cast<UINT64>(getSize());
        const UINT64 allocatedSize = rhiSize * static_cast<UINT64>(getRHI().getFrameInFlight());

        D3D12_RESOURCE_DESC bufferDesc{};
        bufferDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        bufferDesc.Width = allocatedSize;
        bufferDesc.Height = 1;
        bufferDesc.DepthOrArraySize = 1;
        bufferDesc.MipLevels = 1;
        bufferDesc.Format = DXGI_FORMAT_UNKNOWN;
        bufferDesc.SampleDesc.Count = 1;
        bufferDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        bufferDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

        const HRESULT hr = allocator.CreateResource(&allocDesc, &bufferDesc, initialState, nullptr,
                                                    m_allocatedBuffer.allocation.GetAddressOf(), IID_NULL, nullptr);

        if (FAILED(hr))
        {
            RHI_LOG_ERROR(std::format(L"Buffer {}, failed to allocate: HRESULT {}", getNameW(), hr), Api);
            return false;
        }

        return createHandle();
    }

    std::byte* Buffer::beginDynamicUpdate()
    {
        if (getSize() == 0)
            return nullptr;

        if (getUpdateMode() != BufferUpdateMode::Dynamic)
        {
            RHI_LOG_ERROR(
                std::format(L"Buffer {}, to dynamic update an buffer the buffer should use BufferUpdateMode::Dynamic",
                            getNameW()),
                Api);

            return nullptr;
        }

        D3D12_RANGE readRange = {0, 0};
        void* mapped = nullptr;
        if (!m_allocatedBuffer.allocation)
            return nullptr;

        ID3D12Resource* uploadBuffer = m_allocatedBuffer.allocation->GetResource();
        const HRESULT hr = uploadBuffer->Map(0, &readRange, reinterpret_cast<void**>(&mapped));

        if (FAILED(hr))
        {
            RHI_LOG_ERROR(std::format(L"Buffer {}, faile to map buffer", getNameW()), Api);
            return nullptr;
        }

        const size_t frameOffset = static_cast<size_t>(getSize()) * getRHI().getCurrentFrameSlot();
        return static_cast<std::byte*>(mapped) + frameOffset;
    }

    void Buffer::endDynamicUpdate()
    {
        if (getSize() == 0)
            return;

        
        if (!m_allocatedBuffer.allocation)
            return;

        m_allocatedBuffer.allocation->GetResource()->Unmap(0, nullptr);
    }

    ID3D12Resource* Buffer::getNativeBufferFrame()
    {
        return m_allocatedBuffer.allocation ? m_allocatedBuffer.allocation->GetResource() : nullptr;
    }

    const TiRHI::DirectX12::Private::DescriptorHandle* Buffer::getSRVHandleFrame() const
    {
        const size_t index =
            getUpdateMode() == BufferUpdateMode::Dynamic ? getRHI().getCurrentFrameSlot() : 0;

        if (index >= m_srvHandle.size())
            return nullptr;

        const auto& descriptor = m_srvHandle[index];

        return descriptor ? &descriptor.value() : nullptr;
    }

    const TiRHI::DirectX12::Private::DescriptorHandle* Buffer::getUAVHandleFrame() const
    {
        const size_t index =
            getUpdateMode() == BufferUpdateMode::Dynamic ? getRHI().getCurrentFrameSlot() : 0;

        if (index >= m_uavHandle.size())
            return nullptr;

        const auto& descriptor = m_uavHandle[index];

        return descriptor ? &descriptor.value() : nullptr;
    }

    Buffer& Buffer::setLastFrameUsed(uint64_t value)
    {
        m_allocatedBuffer.setLastFrameUsed(value);
        return *this;
    }

    void Buffer::destroy()
    {
        TiRHI::Private::DeferredDeletionQueue& deferredDeletionQueue =
            Device::Private::getDeferredDeletionQueue(getDevice());

        if (m_allocatedBuffer.allocation)
        {
            deferredDeletionQueue.retire(m_allocatedBuffer.getLastFrameUsed(),
                                       [allocation = std::move(m_allocatedBuffer.allocation)]() mutable
                                       { allocation.Reset(); });
        }
   
    }

    bool Buffer::createHandle()
    {
        const bool isDynamic = getUpdateMode() == BufferUpdateMode::Dynamic;
        assert(getSize() % 4 == 0);

        if (!m_allocatedBuffer.allocation)
            return false;

        const size_t nbrOfView = isDynamic ? getRHI().getFrameInFlight() : 1;

        if (((getUsage() & BufferUsage::Constant) != BufferUsage::None) ||
            (getUsage() & BufferUsage::Raw) != BufferUsage::None)
        {
            for (size_t i = 0; i < nbrOfView; i++)
            {
                const D3D12_GPU_VIRTUAL_ADDRESS offset = getSize() * static_cast<D3D12_GPU_VIRTUAL_ADDRESS>(i);

                auto& handle = m_srvHandle.emplace_back(
                    Device::Private::getDescriptorAllocatorCbvSrvUav(getDevice()).create(getDevice()));
                if (!handle)
                    return false;

                D3D12_CONSTANT_BUFFER_VIEW_DESC desc{};
                desc.BufferLocation = m_allocatedBuffer.allocation->GetResource()->GetGPUVirtualAddress() + offset;
                desc.SizeInBytes = getSize();
                getDevice().getNativeDevice()->CreateConstantBufferView(&desc, handle->cpuHandle);
            }
            
        }

        if ((getUsage() & BufferUsage::Raw) != BufferUsage::None)
        {
            for (size_t i = 0; i < nbrOfView; i++)
            {
                const D3D12_GPU_VIRTUAL_ADDRESS offset = getSize() * static_cast<D3D12_GPU_VIRTUAL_ADDRESS>(i);
    
                auto& handle = m_uavHandle.emplace_back(
                    Device::Private::getDescriptorAllocatorCbvSrvUav(getDevice()).create(getDevice()));
                if (!handle)
                    return false;

                D3D12_UNORDERED_ACCESS_VIEW_DESC desc{};
                desc.Format = DXGI_FORMAT_R32_TYPELESS;
                desc.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
                desc.Buffer.FirstElement = offset / static_cast <D3D12_GPU_VIRTUAL_ADDRESS>(4);
                desc.Buffer.NumElements = static_cast<D3D12_GPU_VIRTUAL_ADDRESS>(getSize() / 4);
                desc.Buffer.StructureByteStride = 0;
                desc.Buffer.CounterOffsetInBytes = offset;
                desc.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;

                getDevice().getNativeDevice()->CreateUnorderedAccessView(m_allocatedBuffer.allocation->GetResource(),
                                                                         nullptr, &desc,
                                                                         handle->cpuHandle);
            }
        }
        return true;
    }

} // namespace TiRHI::DirectX12
