#ifndef TITANIUM_DESCRIPTOR_SET_H
#define TITANIUM_DESCRIPTOR_SET_H

#include <algorithm>
#include <ranges>
#include <format>
#include <span>
#include <variant>
#include <vector>
#include <Titanium/RHI-Object.hpp>
#include <Titanium/RHI-SpecialMembers.hpp>
#include <Titanium/RHITypes.hpp>
#include <Titanium/Log.hpp>

namespace TiRHI
{
    template<typename T, typename TDevice, typename TTexture, typename TSampler, typename TBuffer>
    class BaseDescriptorSet : public Object<T, TDevice>
    {
    public:
        using Texture = TTexture;
        using Sampler = TSampler;
        using _Buffer = TBuffer;

        
        template <typename T>
        using BindingValue = std::variant<T, std::vector<T>>;

        template <typename T>
        static void hashCombineBindingValue(uint32_t& hash, const BindingValue<T>& bindingValue)
        {
            hashCombine(hash, bindingValue.index());

            return std::visit(
                [&](auto&& value) 
                { 
                    using VariantBindingValue = std::remove_cvref_t<decltype(value)>;

                    if constexpr (std::is_same_v<std::vector<T>, VariantBindingValue>)
                    {
                        hashCombine(hash, value.size());
                    }
                    else if constexpr (std::is_same_v<T, VariantBindingValue>)
                    {
                        hashCombine(hash, 1);
                    }
                    else
                    {
                        static_assert(std::is_same_v<VariantBindingValue, T> ||
                                          std::is_same_v<VariantBindingValue, std::vector<T>>,
                                      "Unsupported BindingValue");
                    }
                }, bindingValue);
        }

        struct BaseBinding
        {
            uint32_t bindingIndex{0};
            ShaderStageFlags shaderStageFlag{0};

            auto operator<=>(const BaseBinding&) const = default;

            uint32_t hash() const
            {
                uint32_t hashv = 0;
                hashCombine(hashv, bindingIndex);
                hashCombine(hashv, shaderStageFlag);

                return hashv;
            }
        };

        struct SampledTexture : public BaseBinding
        {
            BindingValue<Texture*> texture{nullptr};
            BindingValue<Sampler*> sampler{nullptr};
            auto operator<=>(const SampledTexture&) const = default;

            uint32_t hash() const
            {
                uint32_t hashv = BaseBinding::hash();
                
                hashCombineBindingValue(hashv, texture);
                hashCombineBindingValue(hashv, sampler);

                return hashv;
            }
        };

        struct ConstantBuffer : public BaseBinding
        {
            BindingValue<_Buffer*> buffer{nullptr};
            auto operator<=>(const ConstantBuffer&) const = default;

            uint32_t hash() const
            {
                uint32_t hashv = BaseBinding::hash();

                hashCombineBindingValue(hashv, buffer);

                return hashv;
            }
        };

        struct ReadOnlyBuffer : public BaseBinding
        {
            BindingValue<_Buffer*> buffer{nullptr};
            auto operator<=>(const ReadOnlyBuffer&) const = default;
            uint32_t hash() const
            {
                uint32_t hashv = BaseBinding::hash();

                hashCombineBindingValue(hashv, buffer);

                return hashv;
            }
        };

        struct UnorderedAccessTexture : public BaseBinding
        {
            BindingValue<Texture*> texture{nullptr};
            auto operator<=>(const UnorderedAccessTexture&) const = default;
            uint32_t hash() const
            {
                uint32_t hashv = BaseBinding::hash();

                hashCombineBindingValue(hashv, texture);

                return hashv;
            }
        };

        struct UnorderedAccessBuffer : public BaseBinding
        {
            BindingValue<_Buffer*> buffer{nullptr};
            auto operator<=>(const UnorderedAccessBuffer&) const = default;

             uint32_t hash() const
             {
                uint32_t hashv = BaseBinding::hash();

                hashCombineBindingValue(hashv, buffer);

                return hashv;
             }
        };

        using Binding =
            std::variant<SampledTexture, ConstantBuffer, ReadOnlyBuffer, UnorderedAccessTexture, UnorderedAccessBuffer>;

        struct BindingsLayout
        {
            uint32_t cachedHash;
            std::vector<Binding> bindings;

            bool operator==(const BindingsLayout& other) const
            {
                if (cachedHash != other.cachedHash)
                    return false;

                if (bindings.size() != other.bindings.size())
                    return false;

                for (size_t i = 0; i < bindings.size(); ++i)
                {
                    if (bindings[i].index() != other.bindings[i].index())
                        return false;

                    auto getBase = [](const Binding& binding) -> const BaseBinding&
                    {
                        return std::visit([](const auto& value) -> const BaseBinding& { return value; }, binding);
                    };

                    if (getBase(bindings[i]) != getBase(other.bindings[i]))
                        return false;
                }

                return true;
            }

            bool operator!=(const BindingsLayout& other) const
            {
                return !(*this == other);
            }

            void computeHash()
            {
                cachedHash = 0;

                // Canonicalize binding order.
                // may use better algo
                std::ranges::sort(
                    bindings, {}, [](const Binding& binding)
                    { return std::visit([](const auto& value) { return value.bindingIndex; }, binding); });

                for (const Binding& binding : bindings)
                {
                    const uint32_t bindingHash = std::visit([](const auto& value) { return value.hash(); }, binding);

                    hashCombine(cachedHash, static_cast<uint32_t>(binding.index()));
                    hashCombine(cachedHash, bindingHash);
                }
            }
        };

        struct BindingsLayoutHash
        {
            std::size_t operator()(const BindingsLayout& bindings) const
            {
                return static_cast<size_t>(bindings.cachedHash);
            }
        };

        struct BindingsLayoutEqual
        {
            bool operator()(const BindingsLayout& a, const BindingsLayout& b) const
            {
                return a == b;
            }
        };

        struct DescriptorSetLayoutEntry
        {
            BindingsLayout layout;
            DescriptorSetType type = DescriptorSetType::Traditional;
            uint32_t setIndex;
            bool operator==(const DescriptorSetLayoutEntry&) const = default;
        };

        BaseDescriptorSet() = delete;
        ~BaseDescriptorSet() = default;
        BaseDescriptorSet(const BaseDescriptorSet&) = delete;
        BaseDescriptorSet& operator=(const BaseDescriptorSet&) = delete;

        BaseDescriptorSet(BaseDescriptorSet&& other) noexcept
            : Object<T, TDevice>(std::move(other))
            , m_bindingsLayout(std::exchange(other.m_bindingsLayout, {}))
        {
        }

        BaseDescriptorSet& operator=(BaseDescriptorSet&& other) noexcept
        {
            if (this == &other)
                return *this;
            Object<T, TDevice>::operator=(std::move(other));
            m_bindingsLayout = std::exchange(other.m_bindingsLayout, {});

            return *this;
        }

        BaseDescriptorSet(TDevice& device)
            : Object<T, TDevice>(device)
        {
            static_assert(std::derived_from<T, BaseDescriptorSet<T, TDevice, TTexture, TSampler, _Buffer>>);
        }

        T& bindSampledTexture(ShaderStageFlags shaderStageFlags, Texture* texture, Sampler* sampler,
                              uint32_t bindingIndex)
        {
            if (texture && sampler)
            {
                Binding& binding = m_bindingsLayout.bindings.emplace_back();
                SampledTexture& sampledTexture = binding.template emplace<SampledTexture>();
                sampledTexture.bindingIndex = bindingIndex;
                sampledTexture.shaderStageFlag = shaderStageFlags;
                sampledTexture.texture.template emplace<Texture*>(texture);
                sampledTexture.sampler.template emplace<Sampler*>(sampler);
            }

            return static_cast<T&>(*this);
        };

        T& bindConstantBuffer(ShaderStageFlags shaderStageFlags, _Buffer* buffer, uint32_t bindingIndex)
        {
            assert(buffer && ((buffer->getUsage() & BufferUsage::Constant) != BufferUsage::None));

            if (buffer)
            {
                Binding& binding = m_bindingsLayout.bindings.emplace_back();
                ConstantBuffer& constantBuffer = binding.template emplace<ConstantBuffer>();
                constantBuffer.bindingIndex = bindingIndex;
                constantBuffer.shaderStageFlag = shaderStageFlags;
                constantBuffer.buffer.template emplace<_Buffer*>(buffer);
            }

            return static_cast<T&>(*this);
        };

        T& bindReadOnlyBuffer(ShaderStageFlags shaderStageFlags, _Buffer* buffer, uint32_t bindingIndex,
                              uint32_t count = 1)
        {
            assert(buffer && ((buffer->getUsage() & BufferUsage::Raw) != BufferUsage::None));

            if (buffer)
            {
                Binding& binding = m_bindingsLayout.bindings.emplace_back();
                ReadOnlyBuffer& readOnlyBuffer = binding.template emplace<ReadOnlyBuffer>();
                readOnlyBuffer.bindingIndex = bindingIndex;
                readOnlyBuffer.count = count;
                readOnlyBuffer.shaderStageFlag = shaderStageFlags;
                readOnlyBuffer.buffer.template emplace<_Buffer*>(buffer);
            }

            return static_cast<T&>(*this);
        };

        T& bindUnorderAccesBuffer(ShaderStageFlags shaderStageFlags, _Buffer* buffer, uint32_t bindingIndex,
                                  uint32_t count = 1)
        {
            assert(buffer && ((buffer->getUsage() & BufferUsage::UnorderedAccess) != BufferUsage::None));

            if (buffer)
            {
                Binding& binding = m_bindingsLayout.bindings.emplace_back();
                UnorderedAccessBuffer& unorderedAccessBuffer = binding.template emplace<UnorderedAccessBuffer>();
                unorderedAccessBuffer.bindingIndex = bindingIndex;
                unorderedAccessBuffer.count = count;
                unorderedAccessBuffer.shaderStageFlag = shaderStageFlags;
                unorderedAccessBuffer.buffer.template emplace<_Buffer*>(buffer);
            }

            return static_cast<T&>(*this);
        };

        T& bindUnorderAccesTexture(ShaderStageFlags shaderStageFlags, Texture* texture, uint32_t bindingIndex,
                                   uint32_t count = 1)
        {
            assert(texture && ((texture->getFlags() & TextureFlags::UnorderedAccess) != TextureFlags::None));

            if (texture)
            {
                Binding& binding = m_bindingsLayout.bindings.emplace_back();
                UnorderedAccessTexture& unorderedAccessTexture = binding.template emplace<UnorderedAccessTexture>();
                unorderedAccessTexture.bindingIndex = bindingIndex;
                unorderedAccessTexture.count = count;
                unorderedAccessTexture.shaderStageFlag = shaderStageFlags;
                unorderedAccessTexture.texture.template emplace<Texture*>(texture);
            }

            return static_cast<T&>(*this);
        };

        DescriptorSetType getType() const
        {
            return m_type;
        }

        T& setType(DescriptorSetType descriptorSetType)
        {
            m_type = descriptorSetType;
            return static_cast<T&>(*this);
        }

        const BindingsLayout& getBindingsLayout() const
        {
            return m_bindingsLayout;
        }

        DescriptorSetLayoutEntry asEntry(uint32_t index) const
        {
            DescriptorSetLayoutEntry descriptorSetLayoutEntry;
            descriptorSetLayoutEntry.type = getType();
            descriptorSetLayoutEntry.setIndex = index;
            descriptorSetLayoutEntry.layout = m_bindingsLayout;

            return descriptorSetLayoutEntry;
        }

        bool build()
        {
            m_bindingsLayout.computeHash();
            return static_cast<T&>(*this).buildImpl();
        }

    private:
        DescriptorSetType m_type;

        BindingsLayout m_bindingsLayout;
    };

} // namespace TiRHI

#endif // TITANIUM_DESCRIPTOR_SET_H
