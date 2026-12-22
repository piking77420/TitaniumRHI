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
        , m_tables(std::exchange(other.m_tables, {}))
    {
    }

    DescriptorSet& DescriptorSet::operator=(DescriptorSet&& other) noexcept
    {
        if (this != &other)
        {
            retireAll();
            BaseType::operator=(std::move(other));
            m_tables = std::exchange(other.m_tables, {});
        }
        return *this;
    }

    bool DescriptorSet::buildImpl()
    {
        m_tables.resize(getBindingsLayout().bindings.size());
        return true;
    }

    DescriptorSet::DescriptorTable& DescriptorSet::resetTable(uint32_t index)
    {
        if (index >= m_tables.size())
            m_tables.resize(index + 1);

        // A previous draw may still reference the old table.
        // defered destroy
        retire(index);
        return m_tables[index];
    }

    void DescriptorSet::onWriteImpl(const SampledImage& binding, const SampledImage::ValueType& entries)
    {
        auto& table = resetTable(binding.bindingIndex);
        if (entries.size() != binding.count)
            return;
        table.handles[0] = Device::Private::getDescriptorManager(getDevice()).createTable(getDevice(), entries);
        table.slotCount = table.handles[0] ? 1 : 0;
    }

    void DescriptorSet::onWriteImpl(const SamplerBinding& binding, const SamplerBinding::ValueType& entries)
    {
        auto& table = resetTable(binding.bindingIndex);
        if (entries.size() != binding.count)
            return;
        table.handles[0] = Device::Private::getDescriptorManager(getDevice()).createTable(getDevice(), entries);
        table.slotCount = table.handles[0] ? 1 : 0;
    }

    void DescriptorSet::onWriteImpl(const BufferBinding& binding, const BufferBinding::ValueType& entries)
    {
        const auto index = binding.bindingIndex;
        auto& view = resetTable(index);
        if (entries.size() != binding.count)
            return;

        const size_t slotCount = [&]()
        {
            for (const auto& entry : entries)
            {
                if (!entry.buffer)
                    return static_cast<size_t>(1);
                if (entry.buffer->getFrameMode() == BufferFrameMode::PerFrame)
                    return getRHI().getFrameInFlight();
            }

            return static_cast<size_t>(1);
        }();

        const auto& layout = getBindingsLayout().bindings[index];
        BufferUsage type = BufferUsage::Structured;
        if (std::holds_alternative<ConstantBuffer>(layout))
            type = BufferUsage::Constant;
        else if (std::holds_alternative<UnorderedAccessBuffer>(layout))
            type = BufferUsage::UnorderedAccess;

        auto& allocator = Device::Private::getDescriptorAllocatorCbvSrvUav(getDevice());
        const UINT increment =
            getDevice().getNativeDevice()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        for (size_t slot = 0; slot < slotCount; slot++)
        {
            auto& handle = view.handles[slot];
            handle = allocator.create(getDevice(), binding.count);
            if (!handle)
            {
                RHI_LOG_ERROR(L"Failed to allocate buffer descriptor table", Api);
                retire(index);
                return;
            }

            ++view.slotCount;
            auto destination = handle->cpuHandle;
            for (const auto& entry : entries)
            {
                if (!entry.buffer->createView(type, entry.range, slot, destination))
                {
                    RHI_LOG_ERROR(L"Failed to create buffer view", Api);
                    retire(index);
                    return;
                }
                destination.ptr += increment;
            }
        }
    }

    std::optional<Private::DescriptorHandle> DescriptorSet::getDescriptorTable(uint32_t bindingIndex) const
    {
        if (bindingIndex >= m_tables.size())
            return std::nullopt;

        const auto& view = m_tables[bindingIndex];
        return view.handles[view.slotCount > 1 ? getRHI().getCurrentFrameSlot() : 0];
    }

    void DescriptorSet::retire(size_t index)
    {
        auto& view = m_tables[index];
        if (!view.slotCount)
            return;

        auto& allocator = std::holds_alternative<SamplerBinding>(getBindingsLayout().bindings[index])
                              ? Device::Private::getDescriptorAllocatorSampler(getDevice())
                              : Device::Private::getDescriptorAllocatorCbvSrvUav(getDevice());
        Device::Private::getDeferredDeletionQueue(getDevice())
            .retire(getDevice().getRecordedFrameValue(),
                    [&allocator, old = std::exchange(view, {})]() mutable
                    {
                        for (auto& handle : old.handles)
                            if (handle)
                                allocator.release(*handle);
                    });
    }

    void DescriptorSet::retireAll()
    {
        for (size_t index = 0; index < m_tables.size(); index++)
            retire(index);
    }

} // namespace TiRHI::DirectX12
