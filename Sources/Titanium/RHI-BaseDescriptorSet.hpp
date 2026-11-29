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

        struct BaseBinding
        {
            uint32_t bindingIndex{0};
            uint32_t count{0};
            ShaderStageFlags shaderStageFlag{0};

            auto operator<=>(const BaseBinding&) const = default;

            uint32_t hash() const
            {
                uint32_t hashv = 0;
                hashCombine(hashv, bindingIndex);
                hashCombine(hashv, count);
                hashCombine(hashv, shaderStageFlag);

                return hashv;
            }
        };

        struct SampledTexture : public BaseBinding
        {
            Texture* texture{nullptr};
            Sampler* sampler{nullptr};
            auto operator<=>(const SampledTexture&) const = default;
        };

        struct ConstantBuffer : public BaseBinding
        {
            _Buffer* buffer{nullptr};
            auto operator<=>(const ConstantBuffer&) const = default;
        };

        struct ReadOnlyBuffer : public BaseBinding
        {
            _Buffer* buffer{nullptr};
            auto operator<=>(const ReadOnlyBuffer&) const = default;
        };

        struct UnorderedAccessTexture : public BaseBinding
        {
            Texture* texture{nullptr};
            auto operator<=>(const UnorderedAccessTexture&) const = default;
        };

        struct UnorderedAccessBuffer : public BaseBinding
        {
            _Buffer* buffer{nullptr};
            auto operator<=>(const UnorderedAccessBuffer&) const = default;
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
            , m_descriptorSetType(std::exchange(other.m_descriptorSetType, {}))
            , m_isDirty(std::exchange(other.m_isDirty, {}))
        {
        }

        BaseDescriptorSet& operator=(BaseDescriptorSet&& other) noexcept
        {
            if (this == &other)
                return *this;
            Object<T, TDevice>::operator=(std::move(other));
            m_bindingsLayout = std::exchange(other.m_bindingsLayout, {});
            m_descriptorSetType = std::exchange(other.m_descriptorSetType, {});
            m_isDirty = std::exchange(other.m_isDirty, {});

            return *this;
        }

        BaseDescriptorSet(TDevice& device)
            : Object<T, TDevice>(device)
        {
            static_assert(std::derived_from<T, BaseDescriptorSet<T, TDevice, TTexture, TSampler, _Buffer>>);
        }

        T& bindSampledTexture(ShaderStageFlags shaderStageFlags, Texture* texture, Sampler* sampler,
                              uint32_t bindingIndex, uint32_t count = 1)
        {
            if (texture && sampler)
            {
                Binding& binding = m_bindingsLayout.bindings.emplace_back();
                SampledTexture& sampledTexture = binding.emplace<SampledTexture>();
                sampledTexture.bindingIndex = bindingIndex;
                sampledTexture.count = count;
                sampledTexture.shaderStageFlag = shaderStageFlags;
                sampledTexture.texture = texture;
                sampledTexture.sampler = sampler;
            }

            return static_cast<T&>(*this);
        };

        T& bindConstantBuffer(ShaderStageFlags shaderStageFlags, _Buffer* buffer, uint32_t bindingIndex,
                              uint32_t count = 1)
        {
            assert(buffer && ((buffer->getUsage() & BufferUsage::Constant) != BufferUsage::None));

            if (buffer)
            {
                Binding& binding = m_bindingsLayout.bindings.emplace_back();
                ConstantBuffer& constantBuffer = binding.emplace<ConstantBuffer>();
                constantBuffer.bindingIndex = bindingIndex;
                constantBuffer.count = count;
                constantBuffer.shaderStageFlag = shaderStageFlags;
                constantBuffer.buffer = buffer;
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
                ReadOnlyBuffer& readOnlyBuffer = binding.emplace<ReadOnlyBuffer>();
                readOnlyBuffer.bindingIndex = bindingIndex;
                readOnlyBuffer.count = count;
                readOnlyBuffer.shaderStageFlag = shaderStageFlags;
                readOnlyBuffer.buffer = buffer;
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
                UnorderedAccessBuffer& constantBuffer = binding.emplace<UnorderedAccessBuffer>();
                constantBuffer.bindingIndex = bindingIndex;
                constantBuffer.count = count;
                constantBuffer.shaderStageFlag = shaderStageFlags;
                constantBuffer.buffer = buffer;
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
                UnorderedAccessTexture& unorderedAccessTexture = binding.emplace<UnorderedAccessTexture>();
                unorderedAccessTexture.bindingIndex = bindingIndex;
                unorderedAccessTexture.count = count;
                unorderedAccessTexture.shaderStageFlag = shaderStageFlags;
                unorderedAccessTexture.texture = texture;
            }

            return static_cast<T&>(*this);
        };

        DescriptorSetType getDescriptorSetType() const
        {
            return m_descriptorSetType;
        }

        T& setDescriptorType(DescriptorSetType descriptorSetType)
        {
            m_descriptorSetType = descriptorSetType;
            return static_cast<T&>(*this);
        }

        bool updateSampledTexture(Texture* texture, Sampler* sampler, uint32_t index)
        {
            if (!texture || !sampler)
            {
                RHI_LOG_ERROR(std::format(L"{} invalid param", this->getNameW()), Object::DerivedRhiApi);
                return false;
            }

            if (!onUpdateBindingCheck())
                return false;

            if (!std::holds_alternative<SampledTexture>(m_bindingsLayout.bindings[index]))
            {
                return false;
            }
            SampledTexture& sampledTexture = std::get<SampledTexture>(m_bindingsLayout.bindings[index]);
            sampledTexture.texture = texture;
            sampledTexture.sampler = sampler;

            return true;
        }

        const BindingsLayout& getBindingsLayout() const
        {
            return m_bindingsLayout;
        }

    private:
        BindingsLayout m_bindingsLayout;

        DescriptorSetType m_descriptorSetType = DescriptorSetType::Dynamic;

        bool m_isDirty = false;

        bool onUpdateBindingCheck()
        {
            if (m_descriptorSetType != DescriptorSetType::Dynamic)
            {
                RHI_LOG_ERROR(std::format(L"{} you cannot update an Immutable descriptor set", this->getNameW()),
                              Object::DerivedRhiApi);
                return false;
            }

            return true;
        }
    };

} // namespace TiRHI

#endif // TITANIUM_DESCRIPTOR_SET_H
