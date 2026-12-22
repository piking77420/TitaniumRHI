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
        using _Texture = TTexture;
        using _Sampler = TSampler;
        using _Buffer = TBuffer;

        struct BaseBinding
        {
            uint32_t bindingIndex{0};
            ShaderStageFlags shaderStageFlag{0};
            uint32_t count = 0;

            auto operator<=>(const BaseBinding&) const = default;

            uint32_t hash() const
            {
                uint32_t hashv = 0;
                hashCombine(hashv, bindingIndex);
                hashCombine(hashv, shaderStageFlag);
                hashCombine(hashv, count);

                return hashv;
            }
        };

        struct SampledImage : public BaseBinding
        {
            using ValueType = std::vector<_Texture*>;

            auto operator<=>(const SampledImage&) const = default;
        };

        struct SamplerBinding : public BaseBinding
        {
            using ValueType = std::vector<_Sampler*>;

            auto operator<=>(const SamplerBinding&) const = default;
        };

        struct UnorderedAccessTexture : public BaseBinding
        {
            using ValueType = std::vector<_Texture*>;

            auto operator<=>(const UnorderedAccessTexture&) const = default;
        };

        struct BufferBinding : public BaseBinding
        {
            struct BufferDescriptor
            {
                _Buffer* buffer = nullptr;
                BufferRange range{};
            };
            using ValueType = std::vector<BufferDescriptor>;

            auto operator<=>(const BufferBinding&) const = default;
        };

        struct ConstantBuffer : public BufferBinding
        {
            auto operator<=>(const ConstantBuffer&) const = default;
        };

        struct ReadOnlyBuffer : public BufferBinding
        {
            auto operator<=>(const ReadOnlyBuffer&) const = default;
        };

        struct UnorderedAccessBuffer : public BufferBinding
        {
            auto operator<=>(const UnorderedAccessBuffer&) const = default;
        };

        using Binding =
            std::variant<SampledImage, SamplerBinding, UnorderedAccessTexture, ConstantBuffer,
                         ReadOnlyBuffer, UnorderedAccessBuffer>;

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
                /*
                // Canonicalize binding order.
                // may use better algo
                std::ranges::sort(
                    bindings, {}, [](const Binding& binding)
                    { return std::visit([](const auto& value) { return value.bindingIndex; }, binding); });
                    */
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

        template<typename V>
        struct BindingStorage
        {
            using ValueType = typename V::ValueType;

            ValueType values;
        };

        template<typename Variant>
        struct VariantValueType;

        template<typename... Ts>
        struct VariantValueType<std::variant<Ts...>>
        {
            using type = std::variant<std::monostate, BindingStorage<Ts>...>;
        };

        using BindingValueVariant = typename VariantValueType<Binding>::type;

        BaseDescriptorSet() = delete;
        ~BaseDescriptorSet() = default;
        BaseDescriptorSet(const BaseDescriptorSet&) = delete;
        BaseDescriptorSet& operator=(const BaseDescriptorSet&) = delete;

        BaseDescriptorSet(BaseDescriptorSet&& other) noexcept
            : Object<T, TDevice>(std::move(other))
            , m_type(other.m_type)
            , m_bindingsLayout(std::exchange(other.m_bindingsLayout, {}))
            , m_isDirty(std::exchange(other.m_isDirty, {}))
            , m_hasBeenBuild(std::exchange(other.m_hasBeenBuild, {}))
            , m_bindingValues(std::exchange(other.m_bindingValues, {}))

        {
        }

        BaseDescriptorSet& operator=(BaseDescriptorSet&& other) noexcept
        {
            if (this == &other)
                return *this;
            Object<T, TDevice>::operator=(std::move(other));
            m_type = other.m_type;
            m_bindingsLayout = std::exchange(other.m_bindingsLayout, {});
            m_isDirty = std::exchange(other.m_isDirty, {});
            m_hasBeenBuild = std::exchange(other.m_hasBeenBuild, {});
            m_bindingValues = std::exchange(other.m_bindingValues, {});
            return *this;
        }

        BaseDescriptorSet(TDevice& device)
            : Object<T, TDevice>(device)
        {
            static_assert(std::derived_from<T, BaseDescriptorSet<T, TDevice, TTexture, TSampler, _Buffer>>);
        }

        template<typename V>
        T& declare(ShaderStageFlags shaderStageFlags, uint32_t bindingIndex, uint32_t count = 1)
        {
            if (!isValidBindingDeclaration(count))
                return static_cast<T&>(*this);

            const size_t targetBindingCount = bindingIndex + 1;
            if (m_bindingsLayout.bindings.size() < targetBindingCount)
            {
                m_bindingsLayout.bindings.resize(targetBindingCount);
            }
            auto& bindingVariant = m_bindingsLayout.bindings[bindingIndex];
            auto& binding = bindingVariant.template emplace<V>();

            binding.bindingIndex = bindingIndex;
            binding.shaderStageFlag = shaderStageFlags;
            binding.count = count;

            const size_t targetSize = static_cast<size_t>(bindingIndex) + 1;

            if (m_bindingValues.size() < targetSize)
            {
                m_bindingValues.resize(targetSize);
            }

            m_bindingValues[bindingIndex].template emplace<BindingStorage<V>>();

            return static_cast<T&>(*this);
        };

        template<typename V>
        T& write(uint32_t bindingIndex, typename V::ValueType&& valueType, uint32_t elementOffset = 0)
        {
            if (bindingIndex >= m_bindingValues.size())
            {
                RHI_LOG_ERROR(std::format(L"Descriptor set {} : invalid binding index to write index : {}",
                                          this->getNameW(), bindingIndex),
                              T::Api);

                return static_cast<T&>(*this);
            }

            const auto& bindingVariant = m_bindingsLayout.bindings.at(bindingIndex);

            if (!std::holds_alternative<V>(bindingVariant))
            {
                RHI_LOG_ERROR(std::format(L"Descriptor set {} : invalid binding type to write", this->getNameW()),
                              T::Api);
                return static_cast<T&>(*this);
            }

            const auto& binding = std::get<V>(bindingVariant);

            if (elementOffset >= binding.count)
            {
                RHI_LOG_ERROR(
                    std::format(L"Descriptor set {} : offset to write out of bounds", this->getNameW(), elementOffset),
                    T::Api);
                return static_cast<T&>(*this);
            }

            auto& bindingValue = m_bindingValues[bindingIndex];
            // an vector
            auto& values = std::get<BindingStorage<V>>(bindingValue).values;

            const size_t targetSize = static_cast<size_t>(elementOffset) + valueType.size();

            if (targetSize > binding.count)
            {
                // Log error
                return static_cast<T&>(*this);
            }

            if (values.size() < targetSize)
            {
                values.resize(targetSize);
            }

            std::copy(valueType.begin(), valueType.end(), values.begin() + elementOffset);
            if constexpr (requires(T& set) { set.onWriteImpl(binding, values); })
                static_cast<T&>(*this).onWriteImpl(binding, values);

            m_isDirty = true;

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

        std::span<const BindingValueVariant> getBindingValueVariant() const
        {
            return m_bindingValues;
        }

        bool build()
        {
            assert(!m_hasBeenBuild);

            if (m_hasBeenBuild)
                return false;

            m_bindingsLayout.computeHash();
            const bool success = static_cast<T&>(*this).buildImpl();
            if (success)
            {
                m_hasBeenBuild = true;
            }
            return m_hasBeenBuild;
        }

        void onBind()
        {
            static_cast<T&>(*this).onBindImpl();
        }

    protected:
        bool m_isDirty = false;

    private:
        DescriptorSetType m_type = DescriptorSetType::Traditional;

        BindingsLayout m_bindingsLayout;

        bool m_hasBeenBuild = false;

        std::vector<BindingValueVariant> m_bindingValues;

        bool isValidBindingDeclaration(uint32_t count)
        {
            if (count < 1)
            {
                RHI_LOG_ERROR(std::format(L"Descriptor set {}: invalid declaration count", this->getNameW()), T::Api);
                return false;
            }

            return true;
        }
    };

} // namespace TiRHI

#endif // TITANIUM_DESCRIPTOR_SET_H
