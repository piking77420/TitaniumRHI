#ifndef TITANIUM_DIRECTX12_DESCRIPTOR_SET_H
#define TITANIUM_DIRECTX12_DESCRIPTOR_SET_H

#include <Titanium/API.hpp>
#include <array>
#include <optional>
#include <vector>
#include <DirectX12/Private/DescriptorHandle.hpp>
#include <Titanium/RHITypes.hpp>
#include <Titanium/RHI-BaseDescriptorSet.hpp>
#include <DirectX12/DirectX12-Header.hpp>

namespace TiRHI::DirectX12
{
    class RHI;
    class Device;
    class Texture;
    class Sampler;
    class Buffer;

    class TITANIUM_API DescriptorSet : public BaseDescriptorSet<DescriptorSet, Device, Texture, Sampler, Buffer>
    {
    public:
        static constexpr TiRHI::RhiApi Api = RhiApi::DirectX12;
        using BaseType = typename BaseDescriptorSet<DescriptorSet, Device, Texture, Sampler, Buffer>;
        using BindingsLayout = typename BaseType::BindingsLayout;

        DescriptorSet() = delete;
        ~DescriptorSet();
        DescriptorSet(const DescriptorSet&) = delete;
        DescriptorSet& operator=(const DescriptorSet&) = delete;

        DescriptorSet(DescriptorSet&& other) noexcept;
        DescriptorSet& operator=(DescriptorSet&& other) noexcept;

        DescriptorSet(Device& device)
            : BaseDescriptorSet(device)
        {
        }

        bool buildImpl();

        void onWriteImpl(const BufferBinding& binding, const BufferBinding::ValueType& entries);

        void onWriteImpl(const SampledImage& binding, const SampledImage::ValueType& entries);

        void onWriteImpl(const SamplerBinding& binding, const SamplerBinding::ValueType& entries);

        std::optional<Private::DescriptorHandle> getDescriptorTable(uint32_t bindingIndex) const;

    private:
        friend BaseType;

        struct DescriptorTable
        {
            // A descriptor array occupies one contiguous allocation per slot.
            std::array<std::optional<Private::DescriptorHandle>, MaxFramesInFlight> handles{};
            size_t slotCount = 0;
        };

        std::vector<DescriptorTable> m_tables;

        DescriptorTable& resetTable(uint32_t index);

        void retire(size_t index);

        void retireAll();
    };

} // TiRHI::DirectX12

#endif // TITANIUM_DIRECTX12_DESCRIPTOR_SET_H
