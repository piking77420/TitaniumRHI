#include <DirectX12/DirectX12-Buffer.hpp>
#include <numeric>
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

        const bool hostVisible = getMemory() == BufferMemory::HostVisible;
        const bool writable = (getUsage() & BufferUsage::UnorderedAccess) != BufferUsage::None;
        if (hostVisible && (writable || (getUsage() & BufferUsage::CopyDestination) != BufferUsage::None))
        {
            RHI_LOG_ERROR(L"Upload heaps cannot be UAVs or copy destinations", Api);
            return false;
        }
        allocDesc.HeapType = hostVisible ? D3D12_HEAP_TYPE_UPLOAD : D3D12_HEAP_TYPE_DEFAULT;
        if (hostVisible)
            initialState = D3D12_RESOURCE_STATE_GENERIC_READ;

        uint64_t alignment = (getUsage() & BufferUsage::Constant) != BufferUsage::None
                                 ? D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT
                                 : 4;
        if ((getUsage() & BufferUsage::Structured) != BufferUsage::None)
        {
            if (!getStructureStride() || getStructureStride() % 4 != 0)
            {
                RHI_LOG_ERROR(L"Structured buffers require a nonzero, four-byte aligned structure stride", Api);
                return false;
            }
            // choose an alignement that satisfies both requirements.
            alignment = std::lcm(alignment, uint64_t{getStructureStride()});
        }
        if (!initFrameLayout(alignment))
            return false;

        D3D12_RESOURCE_DESC bufferDesc{};
        bufferDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        bufferDesc.Width = getAllocationSize();
        bufferDesc.Height = 1;
        bufferDesc.DepthOrArraySize = 1;
        bufferDesc.MipLevels = 1;
        bufferDesc.Format = DXGI_FORMAT_UNKNOWN;
        bufferDesc.SampleDesc.Count = 1;
        bufferDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        bufferDesc.Flags = writable ? D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS : D3D12_RESOURCE_FLAG_NONE;

        const HRESULT hr = allocator.CreateResource(&allocDesc, &bufferDesc, initialState, nullptr,
                                                    m_allocatedBuffer.allocation.GetAddressOf(), IID_NULL, nullptr);

        if (FAILED(hr))
        {
            RHI_LOG_ERROR(std::format(L"Buffer {}, failed to allocate: HRESULT {}", getNameW(), hr), Api);
            return false;
        }

        return true;
    }

    std::byte* Buffer::beginDynamicUpdate()
    {
        if (getSize() == 0)
            return nullptr;

        if (getMemory() != BufferMemory::HostVisible)
            return nullptr;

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

        return static_cast<std::byte*>(mapped) + getFrameOffset();
    }

    void Buffer::endDynamicUpdate()
    {
        if (getMemory() != BufferMemory::HostVisible || !m_allocatedBuffer.allocation)
            return;

        const D3D12_RANGE written{getFrameOffset(), getFrameOffset() + getSize()};
        getNativeBufferFrame()->Unmap(0, &written);
    }

    ID3D12Resource* Buffer::getNativeBufferFrame()
    {
        return m_allocatedBuffer.allocation ? m_allocatedBuffer.allocation->GetResource() : nullptr;
    }

    bool Buffer::createView(BufferUsage type, BufferRange range, size_t slot, D3D12_CPU_DESCRIPTOR_HANDLE destination)
    {
        if (range.offset >= getSize() || !getNativeBufferFrame())
            return false;
        const uint64_t remaining = getSize() - range.offset;
        if (range.range == WholeSize)
            range.range = remaining;
        const uint64_t size = range.range;
        if (!size || size > remaining)
            return false;

        const uint64_t offset = getFrameOffset(slot) + range.offset;
        const bool constant = (type & BufferUsage::Constant) != BufferUsage::None;
        if (static_cast<bool>(type & BufferUsage::UnorderedAccess) &&
            !static_cast<bool>(getUsage() & BufferUsage::UnorderedAccess))
            return false;

        const bool structured = (getUsage() & BufferUsage::Structured) != BufferUsage::None;
        const uint32_t stride = structured ? getStructureStride() : 4;

        if (constant && ((getUsage() & BufferUsage::Constant) == BufferUsage::None ||
                         offset % D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT || size > 65536))
        {
            RHI_LOG_ERROR(std::format(L"Buffer {} has an invalid constant buffer view", getNameW()), Api);
            return false;
        }

        if (!constant && (offset % stride || size % stride || size / stride > UINT32_MAX))
        {
            RHI_LOG_ERROR(std::format(L"Buffer {}, bad get view", getNameW()), Api);
            return false;
        }

        auto* resource = getNativeBufferFrame();
        auto* device = getDevice().getNativeDevice().Get();
        if (constant)
        {
            D3D12_CONSTANT_BUFFER_VIEW_DESC desc{};
            desc.BufferLocation = resource->GetGPUVirtualAddress() + offset;
            desc.SizeInBytes = static_cast<UINT>((size + 255) & ~uint64_t{255});
            device->CreateConstantBufferView(&desc, destination);
        }
        else if ((type & BufferUsage::UnorderedAccess) != BufferUsage::None)
        {
            D3D12_UNORDERED_ACCESS_VIEW_DESC desc{};
            desc.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
            desc.Format = structured ? DXGI_FORMAT_UNKNOWN : DXGI_FORMAT_R32_TYPELESS;
            desc.Buffer.FirstElement = offset / stride;
            desc.Buffer.NumElements = static_cast<UINT>(size / stride);
            desc.Buffer.StructureByteStride = structured ? stride : 0;
            desc.Buffer.Flags = structured ? D3D12_BUFFER_UAV_FLAG_NONE : D3D12_BUFFER_UAV_FLAG_RAW;
            device->CreateUnorderedAccessView(resource, nullptr, &desc, destination);
        }
        else
        {
            D3D12_SHADER_RESOURCE_VIEW_DESC desc{};
            desc.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
            desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            desc.Format = structured ? DXGI_FORMAT_UNKNOWN : DXGI_FORMAT_R32_TYPELESS;
            desc.Buffer.FirstElement = offset / stride;
            desc.Buffer.NumElements = static_cast<UINT>(size / stride);
            desc.Buffer.StructureByteStride = structured ? stride : 0;
            desc.Buffer.Flags = structured ? D3D12_BUFFER_SRV_FLAG_NONE : D3D12_BUFFER_SRV_FLAG_RAW;
            device->CreateShaderResourceView(resource, &desc, destination);
        }
        return true;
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

} // namespace TiRHI::DirectX12
