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

        const bool isDynamic = getUpdateMode() == BufferUpdateMode::Dynamic;

        VmaAllocator& allocator = Device::Private::getAllocator(getDevice());
        VkBufferCreateInfo bufferInfo{};
        bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufferInfo.size = isDynamic ? getSize() * getRHI().getFrameInFlight() : getSize();
        bufferInfo.usage = static_cast<VkBufferUsageFlags>(Private::toVulkan(getUsage()));
        bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        VmaAllocationCreateInfo allocInfo{};
        allocInfo.usage = isDynamic
                              ? VmaMemoryUsage::VMA_MEMORY_USAGE_AUTO_PREFER_HOST
                              : VmaMemoryUsage::VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        allocInfo.flags =
            isDynamic ? VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT
                      : VmaAllocationCreateFlags{};
        //allocInfo.flags = isDynamic ? 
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
        if (getSize() == 0)
            return nullptr;

        if (getUpdateMode() != BufferUpdateMode::Dynamic)
        {
            RHI_LOG_ERROR(
                std::format(L"Buffer {}, to dynamic update an buffer the buffer should use BufferUpdateMode Dynamic",
                            getNameW()),
                Api);

            return nullptr;
        }

        Vulkan::Private::AllocatedBuffer* allocatedBuffer = getAllocatedBufferFrame();
        if (!allocatedBuffer)
            return nullptr;

        VmaAllocator& allocator = Device::Private::getAllocator(getDevice());

        void* mapped = nullptr;

        const vk::Result result =
            static_cast<vk::Result>(vmaMapMemory(allocator, allocatedBuffer->allocation, &mapped));

        return !VulkanCheckErrorStatus(result)
                   ? (static_cast<std::byte*>(mapped) + getSize() * getRHI().getCurrentFrameSlot())
                   : nullptr;
    }

    void Buffer::endDynamicUpdate()
    {
        if (getSize() == 0)
            return;

        Vulkan::Private::AllocatedBuffer* allocatedBuffer = getAllocatedBufferFrame();
        if (!allocatedBuffer)
            return;

        VmaAllocator& allocator = Device::Private::getAllocator(getDevice());

        vmaFlushAllocation(allocator, allocatedBuffer->allocation, 0, m_size);

        vmaUnmapMemory(allocator, allocatedBuffer->allocation);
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
            defferdDeferredDeletionQueue.retire(
                m_allocatedBuffer.getLastFrameUsed(),
                [allocator = Device::Private::getAllocator(getDevice()),
                 allocatedBuffer = std::move(m_allocatedBuffer)]()
                {
                    vmaDestroyBuffer(allocator, static_cast<VkBuffer>(allocatedBuffer.buffer),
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
