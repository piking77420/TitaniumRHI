#include <algorithm>

#include <Vulkan/Vulkan-DescriptorSet.hpp>
#include <Vulkan/Private/DescriptorManager.hpp>
#include <Vulkan/Vulkan-Texture.hpp>
#include <Vulkan/Vulkan-Sampler.hpp>
#include <Vulkan/Vulkan-Buffer.hpp>
#include <Vulkan/Vulkan-Device.hpp>
#include <Vulkan/Vulkan-RHI.hpp>

namespace TiRHI::Vulkan
{
    template<typename T>
    struct vkDescriptorType;

    template<>
    struct vkDescriptorType<DescriptorSet::UnorderedAccessBuffer>
    {
        static constexpr vk::DescriptorType NativeType = vk::DescriptorType::eStorageBuffer;
    };

    template<>
    struct vkDescriptorType<DescriptorSet::ReadOnlyBuffer>
    {
        static constexpr vk::DescriptorType NativeType = vk::DescriptorType::eStorageBuffer;
    };

    template<>
    struct vkDescriptorType<DescriptorSet::ConstantBuffer>
    {
        static constexpr vk::DescriptorType NativeType = vk::DescriptorType::eUniformBuffer;
    };

    template<>
    struct vkDescriptorType<DescriptorSet::SampledTexture>
    {
        static constexpr vk::DescriptorType NativeType = vk::DescriptorType::eCombinedImageSampler;
    };

    template<>
    struct vkDescriptorType<DescriptorSet::UnorderedAccessTexture>
    {
        static constexpr vk::DescriptorType NativeType = vk::DescriptorType::eStorageImage;
    };

    void writeDescriptors(Private::DescriptorSetHandle& handle, const DescriptorSet::BindingsLayout& layout,
                          std::span<const DescriptorSet::BindingValueVariant> bindingsValueVariant, vk::Device device)
    {
        auto makeWrite = [&](const DescriptorSet::BaseBinding& binding, size_t frameIndex,
                             uint32_t arrayElement) -> vk::WriteDescriptorSet
        {
            return vk::WriteDescriptorSet{}
                .setDstSet(handle.descriptorSets[frameIndex].descriptorSet)
                .setDstBinding(binding.bindingIndex)
                .setDstArrayElement(arrayElement)
                .setDescriptorCount(1);
        };

        size_t descriptorsPerSet = 0;
        for (const auto& binding : layout.bindings)
        {
            descriptorsPerSet += std::visit([](const auto& value) { return value.count; }, binding);
        }
        const size_t writeCount = handle.descriptorCount * descriptorsPerSet;

        std::vector<vk::WriteDescriptorSet> writes;
        writes.reserve(writeCount);

        std::vector<vk::DescriptorImageInfo> vkDescriptorImageInfos;
        vkDescriptorImageInfos.reserve(writeCount);

        std::vector<vk::DescriptorBufferInfo> vkDescriptorBufferInfo;
        vkDescriptorBufferInfo.reserve(writeCount);

        auto appendImageWrite = [&](const DescriptorSet::BaseBinding& binding, size_t frameIndex, uint32_t arrayElement,
                                    vk::DescriptorType descriptorType, const vk::DescriptorImageInfo& imageInfo)
        {
            vkDescriptorImageInfos.emplace_back(imageInfo);
            auto& descriptorWrite = writes.emplace_back(makeWrite(binding, frameIndex, arrayElement));
            descriptorWrite.setDescriptorType(descriptorType).setPImageInfo(&vkDescriptorImageInfos.back());
        };

        auto appendBufferWrite = [&](const DescriptorSet::BaseBinding& binding, size_t frameIndex,
                                     uint32_t arrayElement, vk::DescriptorType descriptorType,
                                     const vk::DescriptorBufferInfo& bufferInfo)
        {
            vkDescriptorBufferInfo.emplace_back(bufferInfo);
            auto& descriptorWrite = writes.emplace_back(makeWrite(binding, frameIndex, arrayElement));
            descriptorWrite.setDescriptorType(descriptorType).setPBufferInfo(&vkDescriptorBufferInfo.back());
        };

        for (size_t frameIndex = 0; frameIndex < handle.descriptorCount; frameIndex++)
        {
            for (const auto& bindingVariant : layout.bindings)
            {
                std::visit(
                    [&](const auto& binding)
                    {
                        using BindingType = std::remove_cvref_t<decltype(binding)>;
                        if (binding.bindingIndex >= bindingsValueVariant.size())
                        {
                            RHI_LOG_ERROR(
                                std::format(L"Descriptor binding {} has no value storage", binding.bindingIndex),
                                RhiApi::Vulkan);
                            return;
                        }

                        const auto& bindingValueVariant = bindingsValueVariant[binding.bindingIndex];

                        std::visit(
                            [&](const auto& storedValue)
                            {
                                using StoredType = std::remove_cvref_t<decltype(storedValue)>;
                                if constexpr (std::is_same_v<StoredType, std::monostate>)
                                {
                                    return;
                                }
                                else if constexpr (std::is_same_v<BindingType, DescriptorSet::SampledTexture>)
                                {
                                    if constexpr (std::is_same_v<typename StoredType::ValueType,
                                                                 typename BindingType::ValueType>)
                                    {
                                        const size_t count =
                                            std::min(storedValue.values.size(), static_cast<size_t>(binding.count));
                                        for (size_t element = 0; element < count; ++element)
                                        {
                                            const auto& [texture, sampler] = storedValue.values[element];
                                            if (!texture || !sampler)
                                                continue;

                                            vk::DescriptorImageInfo imageInfo{};
                                            imageInfo.setSampler(Sampler::Private::getSampler(*sampler))
                                                .setImageView(Texture::Private::getImageView(*texture))
                                                .setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);

                                            appendImageWrite(binding, frameIndex, static_cast<uint32_t>(element),
                                                             vkDescriptorType<BindingType>::NativeType, imageInfo);
                                        }
                                    }
                                }
                                else if constexpr (std::is_same_v<BindingType, DescriptorSet::UnorderedAccessTexture>)
                                {
                                    if constexpr (std::is_same_v<typename StoredType::ValueType,
                                                                 typename BindingType::ValueType>)
                                    {
                                        const size_t count =
                                            std::min(storedValue.values.size(), static_cast<size_t>(binding.count));
                                        for (size_t element = 0; element < count; ++element)
                                        {
                                            const Texture* texture = storedValue.values[element];
                                            if (!texture)
                                                continue;

                                            vk::DescriptorImageInfo imageInfo{};
                                            imageInfo.setImageView(Texture::Private::getImageView(*texture))
                                                .setImageLayout(vk::ImageLayout::eGeneral);

                                            appendImageWrite(binding, frameIndex, static_cast<uint32_t>(element),
                                                             vkDescriptorType<BindingType>::NativeType, imageInfo);
                                        }
                                    }
                                }
                                else if constexpr (std::is_same_v<BindingType, DescriptorSet::ConstantBuffer> ||
                                                   std::is_same_v<BindingType, DescriptorSet::ReadOnlyBuffer> ||
                                                   std::is_same_v<BindingType, DescriptorSet::UnorderedAccessBuffer>)
                                {
                                    if constexpr (std::is_same_v<typename StoredType::ValueType,
                                                                 typename BindingType::ValueType>)
                                    {
                                        const size_t count =
                                            std::min(storedValue.values.size(), static_cast<size_t>(binding.count));
                                        for (size_t element = 0; element < count; ++element)
                                        {
                                            const Buffer* buffer = storedValue.values[element].buffer;
                                            if (!buffer)
                                                continue;

                                            const auto& allocatedBuffer = buffer->getAllocatedBuffer();
                                            if (!allocatedBuffer)
                                            {
                                                RHI_LOG_ERROR(std::format(L"Descriptor buffer {} is not allocated",
                                                                          buffer->getNameW()),
                                                              RhiApi::Vulkan);
                                                continue;
                                            }

                                            const BufferRange& bufferRange = storedValue.values[element].range;

                                            const vk::DeviceSize bufferSize = buffer->getSize();

                                            if (bufferRange.offset >= bufferSize ||
                                                (bufferRange.range != WholeSize &&
                                                 (!bufferRange.range || bufferRange.range > bufferSize - bufferRange.offset)))
                                            {
                                                RHI_LOG_ERROR(L"Descriptor range exceeds the logical buffer size", RhiApi::Vulkan);
                                                continue;
                                            }
                                            const vk::DeviceSize offset =
                                                buffer->getFrameOffset(frameIndex) + bufferRange.offset;
                                            const vk::DeviceSize range = bufferRange.range == WholeSize
                                                                             ? bufferSize - bufferRange.offset
                                                                             : bufferRange.range;

                                            vk::DescriptorBufferInfo bufferInfo{};
                                            bufferInfo.setBuffer(allocatedBuffer.buffer)
                                                .setOffset(offset)
                                                .setRange(range);

                                            appendBufferWrite(binding, frameIndex, static_cast<uint32_t>(element),
                                                              vkDescriptorType<BindingType>::NativeType, bufferInfo);
                                        }
                                    }
                                }
                                else
                                {
                                    static_assert(AlwaysFalse<BindingType>, "Unsupported descriptor binding type");
                                }
                            },
                            bindingValueVariant);
                    },
                    bindingVariant);
            }
        }

        device.updateDescriptorSets(writes, {});
    }

    DescriptorSet::DescriptorSet(DescriptorSet&& other) noexcept
        : BaseDescriptorSet(std::move(other))
        , m_handle(std::exchange(other.m_handle, {}))
    {
    }
    DescriptorSet& DescriptorSet::operator=(DescriptorSet&& other) noexcept
    {
        if (this == &other)
            return *this;

        BaseDescriptorSet::operator=(std::move(other));
        reset();
        m_handle = std::exchange(other.m_handle, {});

        return *this;
    }

    bool DescriptorSet::buildImpl()
    {

        return true;
    }

    bool DescriptorSet::alloc()
    {
        TiRHI::Vulkan::Private::DescriporManager& descriporManager =
            Device::Private::getDescriptorManager(getDevice(), getType());

        const std::optional<TiRHI::Vulkan::Private::DescriptorSetHandle> handle =
            descriporManager.allocDescriptorsHandle(getDevice().getNativeDevice(), getBindingsLayout(),
                                                    getRHI().getFrameInFlight());
        if (!handle)
            return false;

        for (size_t i = 0; i < handle->descriptorCount; i++)
        {
            vk::DebugUtilsObjectNameInfoEXT nameInfo{};
            nameInfo.objectType = vk::ObjectType::eDescriptorSet;
            nameInfo.objectHandle =
                reinterpret_cast<uint64_t>(static_cast<VkDescriptorSet>(handle->descriptorSets[i].descriptorSet));
            nameInfo.pObjectName = getName().data();

            getDevice().getNativeDevice().setDebugUtilsObjectNameEXT(nameInfo);
        }

        m_handle = *handle;

        return true;
    }

    void DescriptorSet::reset()
    {
        // TODO defreed destroy
        auto& defferedDeleteQueue = Device::Private::getDeferredDeletionQueue(getDevice());

        if (m_handle.descriptorCount > 0)
        {
            TiRHI::Vulkan::Private::DescriporManager& descriporManager =
                Device::Private::getDescriptorManager(getDevice(), getType());
            size_t maxFrame = 0;
            for (size_t i = 0; i < m_handle.descriptorCount; i++)
                maxFrame = std::max(maxFrame, m_handle.descriptorSets[i].getLastFrameUsed());

            // TODO optimse this
            // expensive copy of layout for each vkdescriptor
            // may use an better hash map
            // -> cached value hash unique or use imutable map addrss
            defferedDeleteQueue.retire(maxFrame, [descriptorM = &descriporManager, layout = getBindingsLayout(),
                                                  handle = std::move(m_handle)]() mutable
                                       { descriptorM->release(layout, handle); });

            m_handle = {};
        }
    }

    void DescriptorSet::onBindImpl()
    {
        if (!m_isDirty)
            return;

        reset();

        if (const bool isGood = alloc())
        {
            writeDescriptors(m_handle, getBindingsLayout(), getBindingValueVariant(), getDevice().getNativeDevice());
        }
        m_isDirty = false;
    }

    vk::DescriptorSet DescriptorSet::getDescriptorSetFrame() const
    {
        if (m_handle.descriptorCount == 0)
            return {};

        return m_handle.descriptorSets[getRHI().getCurrentFrameSlot()].descriptorSet;
    }

    std::uint64_t DescriptorSet::getLastFrameUsed(uint32_t frameIndex) const noexcept
    {
        assert(frameIndex < m_handle.descriptorCount);
        if (frameIndex >= m_handle.descriptorCount) [[unlikely]]
        {
            RHI_LOG_FATAL(std::format(L"Invalid access to mark the descriptor set {}", getNameW()), Api);
        }

        return m_handle.descriptorSets[frameIndex].getLastFrameUsed();
    }

    DescriptorSet& DescriptorSet::setLastFrameUsed(uint64_t value, uint32_t frameIndex) noexcept
    {
        assert(frameIndex < m_handle.descriptorCount);
        if (frameIndex >= m_handle.descriptorCount) [[unlikely]]
        {
            RHI_LOG_FATAL(std::format(L"Invalid access to mark the descriptor set {}", getNameW()), Api);
        }

        m_handle.descriptorSets[frameIndex].setLastFrameUsed(value);

        return *this;
    }

} // namespace TiRHI::Vulkan
