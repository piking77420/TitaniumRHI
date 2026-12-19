#include <Vulkan/Vulkan-Buffer.hpp>
#include <Vulkan/Vulkan-Device.hpp>
#include <Vulkan/Private/RHIToVulkan.hpp>
#include <Vulkan/Vulkan-RHI.hpp>
#include <Titanium/Private/DeferredDeletionQueue.hpp>

namespace TiRHI::Vulkan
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

        const bool hostVisible = getMemory() == BufferMemory::HostVisible;
        uint64_t alignment = 1;
        if (getFrameMode() == BufferFrameMode::PerFrame)
        {
            const auto limits = getDevice().getNativePhysicalDevice().getProperties().limits;
            alignment = 4; // Index, indirect and copy offsets.
            if (hostVisible)
                alignment = std::max(alignment, limits.nonCoherentAtomSize);
            if ((getUsage() & BufferUsage::Constant) != BufferUsage::None)
                alignment = std::max(alignment, limits.minUniformBufferOffsetAlignment);
            if ((getUsage() & (BufferUsage::Structured | BufferUsage::Raw | BufferUsage::UnorderedAccess)) !=
                BufferUsage::None)
                alignment = std::max(alignment, limits.minStorageBufferOffsetAlignment);
        }
        if (!initFrameLayout(alignment))
            return false;

        VmaAllocator& allocator = Device::Private::getAllocator(getDevice());
        VkBufferCreateInfo bufferInfo{};
        bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufferInfo.size = getAllocationSize();
        bufferInfo.usage = static_cast<VkBufferUsageFlags>(Private::toVulkan(getUsage()));
        bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        VmaAllocationCreateInfo allocInfo{};
        allocInfo.usage = hostVisible ? VMA_MEMORY_USAGE_AUTO_PREFER_HOST : VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        if (hostVisible)
            allocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        else
            allocInfo.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;

        const vk::Result vkResult = static_cast<vk::Result>(
            vmaCreateBuffer(allocator, &bufferInfo, &allocInfo, reinterpret_cast<VkBuffer*>(&m_allocatedBuffer.buffer),
                            &m_allocatedBuffer.allocation, &m_allocatedBuffer.allocationInfo));

        if (VulkanCheckErrorStatus(vkResult))
            return false;

        vk::DebugUtilsObjectNameInfoEXT nameInfo{};
        nameInfo.objectType = vk::ObjectType::eBuffer;
        nameInfo.objectHandle = reinterpret_cast<uint64_t>(static_cast<VkBuffer>(m_allocatedBuffer.buffer));
        nameInfo.pObjectName = getName().data();

        getDevice().getNativeDevice().setDebugUtilsObjectNameEXT(nameInfo);

        return true;
    }

    std::byte* Buffer::beginDynamicUpdate()
    {
        if (getMemory() != BufferMemory::HostVisible || !isValid())
            return nullptr;

        auto* mapped = static_cast<std::byte*>(m_allocatedBuffer.allocationInfo.pMappedData);
        return mapped ? mapped + getFrameOffset() : nullptr;
    }

    void Buffer::endDynamicUpdate()
    {
        if (getMemory() != BufferMemory::HostVisible || !isValid())
            return;

        const auto result = vmaFlushAllocation(Device::Private::getAllocator(getDevice()), m_allocatedBuffer.allocation,
                                               getFrameOffset(), getSize());
        VulkanCheckErrorStatus(static_cast<vk::Result>(result));
    }

    uint64_t Buffer::getLastFrameUsed() const noexcept
    {
        return m_allocatedBuffer.getLastFrameUsed();
    }

    Buffer& Buffer::setLastFrameUsed(std::uint64_t value) noexcept
    {
        m_allocatedBuffer.setLastFrameUsed(value);
        return *this;
    }

    void Buffer::destroy()
    {
        TiRHI::Private::DeferredDeletionQueue& defferdDeferredDeletionQueue =
            Device::Private::getDeferredDeletionQueue(getDevice());

        if (m_allocatedBuffer.allocation)
        {
            defferdDeferredDeletionQueue.retire(m_allocatedBuffer.getLastFrameUsed(),
                                                [allocator = Device::Private::getAllocator(getDevice()),
                                                 allocatedBuffer = std::move(m_allocatedBuffer)]()
                                                {
                                                    vmaDestroyBuffer(allocator,
                                                                     static_cast<VkBuffer>(allocatedBuffer.buffer),
                                                                     allocatedBuffer.allocation);
                                                });
        }
    }

    vk::Buffer Buffer::getVkBufferFrame()
    {
        Vulkan::Private::AllocatedBuffer* allocatedBuffer = getAllocatedBufferFrame();

        return allocatedBuffer ? allocatedBuffer->buffer : VK_NULL_HANDLE;
    }

    Vulkan::Private::AllocatedBuffer* Buffer::getAllocatedBufferFrame()
    {
        return &m_allocatedBuffer;
    }

} // namespace TiRHI::Vulkan
