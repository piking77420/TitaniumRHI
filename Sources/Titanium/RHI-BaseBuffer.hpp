#ifndef TITANIUM_BASE_BUFFER_H
#define TITANIUM_BASE_BUFFER_H

#include <Titanium/RHI-Object.hpp>

namespace TiRHI
{
    template<typename T, typename TDevice>
    class BaseBuffer : public Object<T, TDevice>
    {
    public:
        using _Derived = T;
        using _Device = TDevice;

        BaseBuffer() = delete;
        ~BaseBuffer() = default;
        BaseBuffer(BaseBuffer&&) noexcept = default;
        BaseBuffer& operator=(BaseBuffer&&) noexcept = default;
        BaseBuffer(TDevice& device)
            : Object<T, TDevice>(device)
        {
            static_assert(std::derived_from<T, BaseBuffer<T, _Device>>);
        }

        _Derived& setSize(uint64_t size)
        {
            m_size = size;
            return static_cast<T&>(*this);
        }

        uint64_t getSize() const
        {
            return m_size;
        }

        _Derived& setUsage(BufferUsage usage)
        {
            m_usage = usage;
            return static_cast<T&>(*this);
        }

        BufferUsage getUsage() const
        {
            return m_usage;
        }

        // Element size for native structured views (e.g. D3D12 SRVs).
        _Derived& setStructureStride(uint32_t stride)
        {
            m_structureStride = stride;
            return static_cast<T&>(*this);
        }

        uint32_t getStructureStride() const
        {
            return m_structureStride;
        }

        _Derived& setMemory(BufferMemory memory)
        {
            m_memory = memory;
            return static_cast<T&>(*this);
        }

        BufferMemory getMemory() const
        {
            return m_memory;
        }

        _Derived& setFrameMode(BufferFrameMode mode)
        {
            m_frameMode = mode;
            return static_cast<T&>(*this);
        }

        BufferFrameMode getFrameMode() const
        {
            return m_frameMode;
        }

        // getSize() and all caller offsets refer to one logical slot, excluding padding.
        uint64_t getFrameOffset(size_t slot) const
        {
            return m_frameMode == BufferFrameMode::PerFrame ? slot * m_frameStride : 0;
        }

        uint64_t getFrameOffset() const
        {
            return getFrameOffset(this->getRHI().getCurrentFrameSlot());
        }

        uint64_t getAllocationSize() const
        {
            return m_frameStride * getSlotCount();
        }

        bool build(_Device& device)
        {
            return static_cast<_Derived&>(*this).build(device);
        }

        bool isValid() const
        {
            return static_cast<_Derived&>(*this).isValid();
        }

        bool isInvalid() const
        {
            return static_cast<_Derived&>(*this).isInvalid();
        }

        operator bool() const
        {
            return static_cast<_Derived&>(*this).operator bool();
        }

        std::byte* beginDynamicUpdate()
        {
            return static_cast<_Derived&>(*this).beginDynamicUpdate();
        }

        void endDynamicUpdate()
        {
            static_cast<_Derived&>(*this).endDynamicUpdate();
        }

        struct ScopedDynamicUpdate
        {
            explicit ScopedDynamicUpdate(_Derived& newBuffer)
                : buffer(newBuffer)
            {
                data = buffer.beginDynamicUpdate();
            }

            ~ScopedDynamicUpdate()
            {
                if (data)
                    buffer.endDynamicUpdate();
                data = nullptr;
            }

            ScopedDynamicUpdate(const ScopedDynamicUpdate&) = delete;
            ScopedDynamicUpdate& operator=(const ScopedDynamicUpdate&) = delete;

            explicit operator bool() const noexcept
            {
                return data != nullptr;
            }

            _Derived& buffer;

            std::byte* data{nullptr};
        };

        ResourceState getState() const
        {
            return m_state;
        }

        _Derived& setState(ResourceState resourceState)
        {
            m_state = resourceState;
            return static_cast<_Derived&>(*this);
        }

    protected:
        uint64_t m_size = {};

        BufferUsage m_usage{BufferUsage::None};

        BufferMemory m_memory = BufferMemory::DeviceLocal;

        BufferFrameMode m_frameMode = BufferFrameMode::Single;

        // Byte distance between each buffer slot
        uint64_t m_frameStride = 0;

        uint32_t m_structureStride = 0;

        size_t getSlotCount() const
        {
            return m_frameMode == BufferFrameMode::PerFrame ? this->getRHI().getFrameInFlight() : 1;
        }

        bool initFrameLayout(uint64_t alignment)
        {
            const size_t count = getSlotCount();
            if (!count || !m_size || !alignment)
                return false;

            m_frameStride = alignUp(m_size, alignment);
            return m_frameStride >= m_size && m_frameStride <= std::numeric_limits<uint64_t>::max() / count;
        }

        ResourceState m_state = ResourceState::Undefined;
    };

} // namespace TiRHI

#endif // TITANIUM_BASE_BUFFER_H
