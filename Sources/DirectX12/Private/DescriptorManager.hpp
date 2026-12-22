#ifndef TITANIUM_DIRECTX12_PRIVATE_DESCRIPTOR_MANAGER_H
#define TITANIUM_DIRECTX12_PRIVATE_DESCRIPTOR_MANAGER_H

#include <vector>
#include <DirectX12/DirectX12-Header.hpp>
#include <DirectX12/DirectX12-DescriptorSet.hpp>

namespace TiRHI::DirectX12::Private
{
    struct DescriptorSetMapping
    {
        uint32_t layoutHash = 0;
        // Each binding has one root table per visible stage.
        using StageIndices = std::array<uint32_t, static_cast<size_t>(ShaderStage::Count)>;
        std::vector<StageIndices> bindings;
    };

    struct D3D12DescriptorRootSignatureLayout
    {
        MComPtr<ID3D12RootSignature> rootSignature;
        std::vector<DescriptorSetMapping> sets;
        uint32_t pushConstantParameterIndex = 0;
    };

    class DescriptorManager
    {
    public:
        using RootSignatureLayoutPtr = std::unique_ptr<D3D12DescriptorRootSignatureLayout>;

        DescriptorManager();
        ~DescriptorManager() = default;

        bool build(const Device& device);

        template<typename Resource>
        std::optional<DescriptorHandle> createTable(Device& device, const std::vector<Resource*>& resources);

        // TODO make a struct
        // to hash that have DescriptorSetLayoutEntries
        // push constant
        // and input assembler
        D3D12DescriptorRootSignatureLayout* getOrCreateD3D12DescriptorRootSignatureLayout(
            const std::span<const DescriptorSet::DescriptorSetLayoutEntry>& layouts,
            const std::optional<PushConstant> pushConstant, bool allowInputAssembler);

        D3D12DescriptorRootSignatureLayout* getEmptyDescriptorRootSignatureLayout();

    private:
        struct RootSignatureLayoutKeyView
        {
            std::span<const DescriptorSet::DescriptorSetLayoutEntry> descriptorsLayouts;
            std::optional<PushConstant> pushConstant;
            bool allowInputAssembler = false;
        };

        struct RootSignatureLayoutKey
        {
            std::vector<DescriptorSet::DescriptorSetLayoutEntry> descriptorsLayouts;
            std::optional<PushConstant> pushConstant;
            bool allowInputAssembler = false;

            [[nodiscard]]
            RootSignatureLayoutKeyView view() const
            {
                return {descriptorsLayouts, pushConstant, allowInputAssembler};
            }
        };

        struct BindingsLayoutsHash
        {
            using is_transparent = void;

            size_t operator()(const RootSignatureLayoutKeyView& key) const noexcept
            {
                uint32_t hash = 0;
                hashCombine(hash, static_cast<uint32_t>(key.descriptorsLayouts.size()));

                for (const auto& entry : key.descriptorsLayouts)
                {
                    hashCombine(hash, entry.setIndex);
                    hashCombine(hash, entry.layout.cachedHash);
                }

                hashCombine(hash, key.pushConstant.has_value());

                if (key.pushConstant)
                {
                    hashCombine(hash, key.pushConstant->flag);
                    hashCombine(hash, key.pushConstant->size);
                }

                hashCombine(hash, key.allowInputAssembler);

                return static_cast<size_t>(hash);
            }

            size_t operator()(const RootSignatureLayoutKey& key) const noexcept
            {
                return (*this)(key.view());
            }
        };

        struct BindingsLayoutsEqual
        {
            using is_transparent = void;

            bool operator()(const RootSignatureLayoutKeyView& a, const RootSignatureLayoutKeyView& b) const
            {
                if (a.allowInputAssembler != b.allowInputAssembler)
                    return false;

                if (a.pushConstant.has_value() != b.pushConstant.has_value())
                    return false;

                if (a.pushConstant)
                {
                    if (a.pushConstant->flag != b.pushConstant->flag || a.pushConstant->size != b.pushConstant->size)
                        return false;
                }

                if (a.descriptorsLayouts.size() != b.descriptorsLayouts.size())
                    return false;

                for (size_t i = 0; i < a.descriptorsLayouts.size(); i++)
                {
                    if (a.descriptorsLayouts[i].setIndex != b.descriptorsLayouts[i].setIndex)
                        return false;

                    if (a.descriptorsLayouts[i].layout != b.descriptorsLayouts[i].layout)
                        return false;
                }

                return true;
            }

            bool operator()(const RootSignatureLayoutKey& a, const RootSignatureLayoutKey& b) const
            {
                return (*this)(a.view(), b.view());
            }

            bool operator()(const RootSignatureLayoutKey& a, const RootSignatureLayoutKeyView& b) const
            {
                return (*this)(a.view(), b);
            }

            bool operator()(const RootSignatureLayoutKeyView& a, const RootSignatureLayoutKey& b) const
            {
                return (*this)(a, b.view());
            }
        };

        ID3D12Device* m_device{nullptr};

        D3D12_ROOT_SIGNATURE_FLAGS m_heapIndexingFlags = D3D12_ROOT_SIGNATURE_FLAG_NONE;

        std::unordered_map<RootSignatureLayoutKey, RootSignatureLayoutPtr, BindingsLayoutsHash, BindingsLayoutsEqual>
            m_rootSignatureMap;

        D3D12DescriptorRootSignatureLayout m_emptyDescriptorRootSignatureLayout;
    };

} // namespace TiRHI::DirectX12::Private

#endif // TITANIUM_DIRECTX12_PRIVATE_DESCRIPTOR_MANAGER_H
