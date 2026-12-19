#include <DirectX12/DirectX12-DescriptorSet.hpp>
#include <DirectX12/DirectX12-Buffer.hpp>
#include <DirectX12/DirectX12-Device.hpp>
#include <DirectX12/DirectX12-RHI.hpp>

namespace TiRHI::DirectX12
{
    DescriptorSet::~DescriptorSet()
    {
        retireAll();
    }

    DescriptorSet::DescriptorSet(DescriptorSet&& other) noexcept
        : BaseType(std::move(other))
        , m_bufferViews(std::exchange(other.m_bufferViews, {}))
    {
    }

    DescriptorSet& DescriptorSet::operator=(DescriptorSet&& other) noexcept
    {
        if (this != &other)
        {
            retireAll();
            BaseType::operator=(std::move(other));
            m_bufferViews = std::exchange(other.m_bufferViews, {});
        }
        return *this;
    }

    bool DescriptorSet::buildImpl()
    {
        m_bufferViews.resize(getBindingsLayout().bindings.size());
        return true;
    }

    void DescriptorSet::onWriteImpl(const BufferBinding& binding, const BufferBinding::ValueType& entries)
    {
        const auto index = binding.bindingIndex;
        if (index >= m_bufferViews.size())
            m_bufferViews.resize(index + 1);

        // A previous draw may still reference the old table. Never overwrite it in place.
        auto& view = m_bufferViews[index];
        retire(view);
        if (entries.empty())
            return;

        size_t slotCount = 1;
        for (const auto& entry : entries)
        {
            if (!entry.buffer)
                return;
            if (entry.buffer->getFrameMode() == BufferFrameMode::PerFrame)
                slotCount = getRHI().getFrameInFlight();
        }

        const auto& layout = getBindingsLayout().bindings[index];
        BufferUsage type = BufferUsage::Structured;
        if (std::holds_alternative<ConstantBuffer>(layout))
            type = BufferUsage::Constant;
        else if (std::holds_alternative<UnorderedAccessBuffer>(layout))
            type = BufferUsage::UnorderedAccess;

        auto& allocator = Device::Private::getDescriptorAllocatorCbvSrvUav(getDevice());
        const auto increment = getDevice().getNativeDevice()->GetDescriptorHandleIncrementSize(
            D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        for (size_t slot = 0; slot < slotCount; ++slot)
        {
            auto& handle = view.handles[slot];
            handle = allocator.create(getDevice(), binding.count);
            if (!handle)
            {
                RHI_LOG_ERROR(L"Failed to allocate buffer descriptor table", Api);
                retire(view);
                return;
            }

            ++view.slotCount;
            auto destination = handle->cpuHandle;
            for (const auto& entry : entries)
            {
                if (!entry.buffer->createView(type, entry.range, slot, destination))
                {
                    RHI_LOG_ERROR(L"Failed to create buffer view", Api);
                    retire(view);
                    return;
                }
                destination.ptr += increment;
            }
        }
    }

    std::optional<Private::DescriptorHandle> DescriptorSet::getBufferView(uint32_t bindingIndex) const
    {
        if (bindingIndex >= m_bufferViews.size())
            return std::nullopt;

        const auto& view = m_bufferViews[bindingIndex];
        return view.handles[view.slotCount > 1 ? getRHI().getCurrentFrameSlot() : 0];
    }

    void DescriptorSet::retire(BufferView& view)
    {
        if (!view.slotCount)
            return;

        auto& allocator = Device::Private::getDescriptorAllocatorCbvSrvUav(getDevice());
        Device::Private::getDeferredDeletionQueue(getDevice()).retire(
            getDevice().getRecordedFrameValue(), [&allocator, old = std::exchange(view, {})]() mutable
            {
                for (auto& handle : old.handles)
                    if (handle)
                        allocator.release(*handle);
            });
    }

    void DescriptorSet::retireAll()
    {
        for (auto& view : m_bufferViews)
            retire(view);
    }

} // namespace TiRHI::DirectX12
