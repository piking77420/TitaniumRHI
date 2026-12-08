#include <Vulkan/Private/DescriptorManager.hpp>
#include <Titanium/Log.hpp>

#include <Vulkan/Private/RHIToVulkan.hpp>
#include <Vulkan/Vulkan-DescriptorSet.hpp>
#include <Vulkan/Vulkan-Texture.hpp>
#include <Vulkan/Vulkan-Sampler.hpp>
#include <Vulkan/Vulkan-Buffer.hpp>

namespace TiRHI::Vulkan::Private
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

    std::optional<DescriporManager::DescriptorSetHandle>
    DescriporManager::allocAndWriteDescriptors(vk::Device device, const BindingsLayout& layout, size_t count)
    {
        if (m_device == VK_NULL_HANDLE)
        {
            m_device = device;
        }
        else if (m_device != device)
        {
            RHI_LOG_FATAL(L"DescriptorManager: Cannot use multiple Vulkan devices.", RhiApi::Vulkan);
        }

        std::optional<std::tuple<DescriporManager::PoolCache*, DescriporManager::LayoutCache*, size_t>> cache =
            tryGetOrCreateAllocator(device, layout, count);

        if (!cache)
            return {};

        DescriporManager::PoolCache* poolCache = std::get<DescriporManager::PoolCache*>(*cache);
        DescriporManager::LayoutCache* layoutCache = std::get<DescriporManager::LayoutCache*>(*cache);

        // allocate from pool
        DescriptorSetHandle handle;
        handle.descriptorCount = count;
        handle.poolIndex = std::get<size_t>(*cache);

        std::array<vk::DescriptorSetLayout, MaxFramesInFlight> layouts{};
        layouts.fill(layoutCache->layout.get());

        vk::DescriptorSetAllocateInfo allocInfo{};
        allocInfo.setDescriptorPool(poolCache->pool.get())
            .setDescriptorSetCount(static_cast<uint32_t>(count))
            .setPSetLayouts(layouts.data());

        std::array<vk::DescriptorSet, MaxFramesInFlight> allocatedSet;

        vk::Result result = device.allocateDescriptorSets(&allocInfo, allocatedSet.data());
        if (result != vk::Result::eSuccess)
        {
            RHI_LOG_ERROR(L"Faile to allocated Descriptor set", RhiApi::Vulkan);
            return std::nullopt;
        }

        // write into handle
        for (size_t i = 0; i < count; i++)
        {
            handle.descriptorSets[i].descriptorSet = allocatedSet[i];
        }

        poolCache->remainingSize -= count;

        writeDescriptors(handle, layout, *layoutCache);

        return handle;
    }

    void DescriporManager::release(const BindingsLayout& layout, DescriptorSetHandle& descriptorSetHandle)
    {
        // TODO CALL THIS IN DEFFERED DESTROY
        auto it = m_descriptorPoolMap.find(layout);
        if (it == m_descriptorPoolMap.end())
            return;

        auto& pools = it->second;
        if (descriptorSetHandle.poolIndex >= pools.size())
            return;

        if (m_device == VK_NULL_HANDLE)
            return;

        std::array<vk::DescriptorSet, MaxFramesInFlight> allocatedSet;
        for (size_t i = 0; i < descriptorSetHandle.descriptorCount; i++)
            allocatedSet[i] = descriptorSetHandle.descriptorSets[i].descriptorSet;

        m_device.freeDescriptorSets(pools[descriptorSetHandle.poolIndex].pool.get(),
                                    std::span(allocatedSet.data(), descriptorSetHandle.descriptorCount));

        pools[descriptorSetHandle.poolIndex].remainingSize += descriptorSetHandle.descriptorCount;

        descriptorSetHandle = {}; // reset
    }

    void DescriporManager::release(const BindingsLayout& layout, size_t poolIndex, vk::DescriptorSet& vkDescriptorSet)
    {
        // TODO CALL THIS IN DEFFERED DESTROY
        auto it = m_descriptorPoolMap.find(layout);
        if (it == m_descriptorPoolMap.end())
            return;

        auto& pools = it->second;
        if (poolIndex >= pools.size())
            return;

        if (m_device == VK_NULL_HANDLE)
            return;

        m_device.freeDescriptorSets(pools[poolIndex].pool.get(), vkDescriptorSet);

        pools[poolIndex].remainingSize += 1;

        vkDescriptorSet = VK_NULL_HANDLE; // reset
    }

    vk::DescriptorSetLayout DescriporManager::getDescriptorSetLayout(const BindingsLayout& layout)
    {
        auto it = m_descriptorLayoutMap.find(layout);

        if (it == m_descriptorLayoutMap.end())
            return VK_NULL_HANDLE;

        return it->second.layout.get();
    }

    std::optional<std::tuple<DescriporManager::PoolCache*, DescriporManager::LayoutCache*, size_t>>
    DescriporManager::tryGetOrCreateAllocator(vk::Device device, const Vulkan::DescriptorSet::BindingsLayout& layout,
                                              size_t count)
    {
        if (device == VK_NULL_HANDLE || count == 0 || count > MaxFramesInFlight || count > CommandPoolCapacity)
        {
            return std::nullopt;
        }

        // look for existing layout
        LayoutCache* layoutCache = vkLayoutFromRhiLayout(device, layout);
        if (layoutCache == nullptr)
            return {};

        auto& poolCache = m_descriptorPoolMap[layout];
        if (!poolCache.empty())
        {
            size_t findIndex = std::numeric_limits<size_t>::max();
            for (size_t i = 0; i < poolCache.size(); i++)
            {
                auto& pool = poolCache[i];
                if (pool.remainingSize >= count)
                {
                    findIndex = i;
                    break;
                }
            }

            if (findIndex != std::numeric_limits<size_t>::max())
            {
                return std::tuple<DescriporManager::PoolCache*, DescriporManager::LayoutCache*, size_t>(
                    &poolCache[findIndex], layoutCache, findIndex);
            }
        }

        // new pool
        vk::DescriptorPoolCreateInfo descriptorPoolCreateInfo{};
        descriptorPoolCreateInfo.setMaxSets(DescriporManager::CommandPoolCapacity)
            .setPoolSizes(layoutCache->poolSize)
            .setFlags(descriptorPoolCreateFlags);

        vk::UniqueDescriptorPool pool = device.createDescriptorPoolUnique(descriptorPoolCreateInfo);
        if (!pool)
            return {};

        auto& cachedPool = poolCache.emplace_back();
        cachedPool.pool = std::move(pool);
        cachedPool.remainingSize = CommandPoolCapacity;

        return std::tuple<DescriporManager::PoolCache*, DescriporManager::LayoutCache*, size_t>(
            &cachedPool, layoutCache, (poolCache.size() - 1));
    }

    DescriporManager::LayoutCache* DescriporManager::vkLayoutFromRhiLayout(vk::Device device,
                                                                           const BindingsLayout& layout)
    {
        auto it = m_descriptorLayoutMap.find(layout);
        if (it != m_descriptorLayoutMap.cend())
        {
            return &it->second;
        }

        std::vector<vk::DescriptorSetLayoutBinding> bindings;
        bindings.reserve(layout.bindings.size());

        std::vector<vk::DescriptorPoolSize> poolSize;
        poolSize.reserve(layout.bindings.size());

        std::vector<vk::DescriptorBindingFlags> bindingFlags;
        bindingFlags.resize(m_descriptorBindingFlags == vk::DescriptorBindingFlags{0} ? 0 : layout.bindings.size(),
                        m_descriptorBindingFlags);

        for (const auto& binding : layout.bindings)
        {
            vk::DescriptorSetLayoutBinding vkBinding{};
            // clang-format off
            std::visit(
                [&](const auto& value)
                {
                    using T = std::remove_cvref_t<decltype(value)>;

                    vkBinding.binding = value.bindingIndex;
                    vkBinding.descriptorCount = value.count;
                    vkBinding.stageFlags = Private::toVulkan(value.shaderStageFlag);
                    if constexpr (std::is_same_v<T, Vulkan::DescriptorSet::SampledTexture>)
                    {
                        vkBinding.descriptorType = vk::DescriptorType::eCombinedImageSampler;
                    }
                    else if constexpr (std::is_same_v<T, DescriptorSet::ConstantBuffer>)
                    {
                        vkBinding.descriptorType = vk::DescriptorType::eUniformBuffer;
                    }
                    else if constexpr (std::is_same_v<T, DescriptorSet::UnorderedAccessTexture>)
                    {
                        vkBinding.descriptorType = vk::DescriptorType::eStorageImage;
                    }
                     else if constexpr (std::is_same_v<T, DescriptorSet::ReadOnlyBuffer> 
                         || std::is_same_v<T, DescriptorSet::UnorderedAccessBuffer> )
                    {
                        vkBinding.descriptorType = vk::DescriptorType::eStorageBuffer;
                    }
                    else
                    {
                        static_assert(false);
                    }
                    if (vkBinding.descriptorCount > 0)
                    {
                        // TODO avoid to empalce back each time may combine DescriptorPoolSize
                        poolSize.emplace_back(
                            vkBinding.descriptorType,
                            vkBinding.descriptorCount * CommandPoolCapacity
                        );
                    }
                },
                binding);

            // clang-format on
            bindings.emplace_back(vkBinding);
        }

        vk::DescriptorSetLayoutBindingFlagsCreateInfo descriptorSetLayoutBindingFlagsCreateInfo{};
        descriptorSetLayoutBindingFlagsCreateInfo.setPBindingFlags(bindingFlags.data())
            .setBindingCount(bindingFlags.size());

        vk::DescriptorSetLayoutCreateInfo descriptorSetLayoutCreateInfo{};
        // clang-format off
        descriptorSetLayoutCreateInfo
            .setBindings(bindings)
            .setBindingCount(static_cast<uint32_t>(bindings.size()))
            .setPNext(m_descriptorBindingFlags != vk::DescriptorBindingFlags{0} ?  &descriptorSetLayoutBindingFlagsCreateInfo : nullptr)
            .setFlags(m_descriptorSetLayoutCreateFlags);
        // clang-format on
        vk::UniqueDescriptorSetLayout vkLayout = device.createDescriptorSetLayoutUnique(descriptorSetLayoutCreateInfo);

        if (!vkLayout)
        {
            RHI_LOG_ERROR(L"Failed to create UniqueDescriptorSetLayout", RhiApi::Vulkan);
            return nullptr;
        }

        vk::DescriptorSetLayout outLayout = vkLayout.get();
        auto& place = m_descriptorLayoutMap[layout];
        place = LayoutCache{.layout = std::move(vkLayout), .poolSize = std::move(poolSize)};
        return &place;
    }

    void DescriporManager::writeDescriptors(DescriptorSetHandle& handle, const BindingsLayout& layout,
                                            LayoutCache& layoutCache)
    {
        // Count and reserver
        // TODO HANDLE BUFFER
        const size_t writeCount = handle.descriptorCount * layout.bindings.size();

        std::vector<vk::WriteDescriptorSet> writes;
        writes.reserve(writeCount);

        std::vector<vk::DescriptorImageInfo> vkDescriptorImageInfos;
        vkDescriptorImageInfos.reserve(writeCount);

        std::vector<vk::DescriptorBufferInfo> vkDescriptorBufferInfo;
        vkDescriptorBufferInfo.reserve(writeCount);

        for (size_t i = 0; i < handle.descriptorCount; i++)
        {
            for (const auto& binding : layout.bindings)
            {
                auto& descriptorWrite = writes.emplace_back();

                std::visit(
                    [&](auto&& element)
                    {
                        // TODO HANDLE ARRAY AN other
                        descriptorWrite.setDstSet(handle.descriptorSets[i].descriptorSet)
                            .setDstBinding(element.bindingIndex)
                            .setDstArrayElement(0)
                            .setDescriptorCount(1);
                        assert(element.count == 1);
                    },
                    binding);

                std::visit(
                    [&](const auto& value)
                    {
                        using T = std::remove_cvref_t<decltype(value)>;
                        if constexpr (std::is_same_v<T, DescriptorSet::SampledTexture>)
                        {
                            vk::ImageLayout layout = vk::ImageLayout::eShaderReadOnlyOptimal;

                            auto& descriptorImageInfo = vkDescriptorImageInfos.emplace_back();
                            descriptorImageInfo.setSampler(Sampler::Private::getSampler(*value.sampler))
                                .setImageView(Texture::Private::getImageView(*value.texture))
                                .setImageLayout(layout);

                            descriptorWrite.setDescriptorType(vkDescriptorType<T>::NativeType)
                                .setPImageInfo(&descriptorImageInfo);
                        }
                        else if constexpr (std::is_same_v<T, DescriptorSet::ConstantBuffer> ||
                                           std::is_same_v<T, DescriptorSet::ReadOnlyBuffer> ||
                                           std::is_same_v<T, DescriptorSet::UnorderedAccessBuffer>)
                        {
                            if (!value.buffer)
                                return;

                            const Vulkan::Private::AllocatedBuffer& allocatedBuffer = std::as_const(*value.buffer).getAllocatedBuffer();

                            if (!allocatedBuffer)
                            {
                                RHI_LOG_ERROR(std::format(L"Descriptor Manager, Buffer {} should be valid before "
                                                          L"binding to descriptor set",
                                                          value.buffer->getNameW()),
                                              TiRHI::RhiApi::Vulkan);
                                return;
                            }

                            const bool isDynamic = value.buffer->getUpdateMode() == BufferUpdateMode::Dynamic;
                            const vk::DeviceSize range = static_cast<vk::DeviceSize>(value.buffer->getSize());
                            const vk::DeviceSize offset =
                                isDynamic ? static_cast<vk::DeviceSize>(i) * range : static_cast<vk::DeviceSize>(0);

                            auto& bufferInfo = vkDescriptorBufferInfo.emplace_back()
                                                   .setBuffer(allocatedBuffer.buffer)
                                                   .setOffset(offset)
                                                   .setRange(range);

                            descriptorWrite.setDescriptorType(vkDescriptorType<T>::NativeType)
                                .setPBufferInfo(&bufferInfo);
                        }
                        else if constexpr (std::is_same_v<T, DescriptorSet::UnorderedAccessTexture>)
                        {
                            vk::ImageLayout layout = vk::ImageLayout::eGeneral;

                            auto& descriptorImageInfo = vkDescriptorImageInfos.emplace_back();
                            descriptorImageInfo.setSampler({})
                                .setImageView(Texture::Private::getImageView(*value.texture))
                                .setImageLayout(layout);

                            descriptorWrite.setDescriptorType(vkDescriptorType<T>::NativeType)
                                .setPImageInfo(&descriptorImageInfo);
                        }
                    },
                    binding);
            }
        }

        m_device.updateDescriptorSets(writes, {});
    }

} // TiRHI::Vulkan::Private
