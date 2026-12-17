#include <bit>
#include <type_traits>
#include <DirectX12/Private/DescriptorManager.hpp>
#include <DirectX12/Private/RhiToDirectX12.hpp>

namespace TiRHI::DirectX12::Private
{
    template<typename T>
    struct DX12DescriptorType;

    template<typename T>
    struct DX12DescriptorType;

    template<>
    struct DX12DescriptorType<DescriptorSet::ConstantBuffer>
    {
        static constexpr D3D12_DESCRIPTOR_RANGE_TYPE NativeType = D3D12_DESCRIPTOR_RANGE_TYPE_CBV;
    };

    template<>
    struct DX12DescriptorType<DescriptorSet::ReadOnlyBuffer>
    {
        static constexpr D3D12_DESCRIPTOR_RANGE_TYPE NativeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    };

    template<>
    struct DX12DescriptorType<DescriptorSet::UnorderedAccessBuffer>
    {
        static constexpr D3D12_DESCRIPTOR_RANGE_TYPE NativeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
    };

    template<>
    struct DX12DescriptorType<DescriptorSet::UnorderedAccessTexture>
    {
        static constexpr D3D12_DESCRIPTOR_RANGE_TYPE NativeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
    };

    struct DescriptorRangeKey
    {
        D3D12_DESCRIPTOR_RANGE_TYPE type;
        uint32_t count;
        uint32_t bindingIndex;
        uint32_t setIndex;
        D3D12_DESCRIPTOR_RANGE_FLAGS flags;
        uint32_t offset;

        bool operator==(const DescriptorRangeKey&) const = default;
    };

    struct DescriptorRangeKeyHash
    {
        uint32_t operator()(const DescriptorRangeKey& key) const noexcept
        {
            uint32_t hash = 0;

            hashCombine(hash, static_cast<uint32_t>(key.type));
            hashCombine(hash, key.count);
            hashCombine(hash, key.bindingIndex);
            hashCombine(hash, key.setIndex);
            hashCombine(hash, static_cast<uint32_t>(key.flags));
            hashCombine(hash, key.offset);

            return hash;
        }
    };

    struct RangeBuilder
    {
        struct PendingRangeReference
        {
            uint32_t rootParameterIndex;
            uint32_t rangeIndex;
        };

        std::unordered_map<DescriptorRangeKey, uint32_t, DescriptorRangeKeyHash> rangeIndices;
        std::vector<D3D12_DESCRIPTOR_RANGE1> ranges;
        std::vector<PendingRangeReference> pendingRanges;

        uint32_t getOrCreateRangeIndex(const DescriptorRangeKey& key)
        {
            if (auto it = rangeIndices.find(key); it != rangeIndices.end())
            {
                return it->second;
            }

            const uint32_t index = static_cast<uint32_t>(ranges.size());

            ranges.push_back({.RangeType = key.type,
                              .NumDescriptors = key.count,
                              .BaseShaderRegister = key.bindingIndex,
                              .RegisterSpace = key.setIndex,
                              .Flags = key.flags,
                              .OffsetInDescriptorsFromTableStart = key.offset});

            rangeIndices.emplace(key, index);

            return index;
        }

        void addReference(uint32_t rootParameterIndex, uint32_t rangeIndex)
        {
            pendingRanges.push_back({rootParameterIndex, rangeIndex});
        }

        void resolve(std::vector<D3D12_ROOT_PARAMETER1>& parameters) const
        {
            for (const auto& reference : pendingRanges)
            {
                auto& parameter = parameters[reference.rootParameterIndex];

                parameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;

                parameter.DescriptorTable.NumDescriptorRanges = 1;
                parameter.DescriptorTable.pDescriptorRanges = &ranges[reference.rangeIndex];
            }
        }
    };

    DescriptorManager::DescriptorManager()
    {
    }

    bool DescriptorManager::build(MComPtr<ID3D12Device> device)
    {
        m_device = device.Get();
        if (!m_device)
            return false;

        D3D12_ROOT_SIGNATURE_DESC rootDesc{};
        rootDesc.NumParameters = 0;
        rootDesc.pParameters = nullptr;
        rootDesc.NumStaticSamplers = 0;
        rootDesc.pStaticSamplers = nullptr;
        rootDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

        MComPtr<ID3DBlob> signatureBlob;
        MComPtr<ID3DBlob> errorBlob;

        HRESULT hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signatureBlob, &errorBlob);

        hr = m_device->CreateRootSignature(0, signatureBlob->GetBufferPointer(), signatureBlob->GetBufferSize(),
                                           IID_PPV_ARGS(&m_emptyDescriptorRootSignatureLayout.rootSignature));
        if (FAILED(hr))
        {
            RHI_LOG_ERROR(L"Failed to create empty root signature", RhiApi::DirectX12);
        }

        return true;
    }

    auto DescriptorManager::getOrCreateD3D12DescriptorRootSignatureLayout(
        const std::span<const DescriptorSet::DescriptorSetLayoutEntry>& DescriptorSetLayoutEntries,
        const std::optional<PushConstant> pushConstant, bool allowInputAssembler) -> D3D12DescriptorRootSignatureLayout*
    {
        if (!m_device)
            return nullptr;
        // Create a view key
        // that avoid to copy the actual binding as vector
        RootSignatureLayoutKeyView keyView{DescriptorSetLayoutEntries, pushConstant, true};

        // if there already a root signature with same signature
        // then return it
        auto it = m_rootSignatureMap.find(keyView);
        if (it != m_rootSignatureMap.end())
        {
            return it->second.get();
        }

        static_assert(static_cast<size_t>(ShaderStage::Count) == 14);
        static_assert(static_cast<size_t>(ShaderStageFlags::Callable) == 1u << 13);

        RangeBuilder rangesBuilder;
        SpaceDescriptor spaceDescriptor;
        RootParameterTable& rootParameterTable = spaceDescriptor.rootParameterTable;
        BindingsSetTableOffset& bindingsSetTableOffset = spaceDescriptor.bindingsSetTableOffset;
        std::vector<D3D12_ROOT_PARAMETER1> parameters;

        // D3D12 has a 64-DWORD root signature limit. Each descriptor table root parameter costs one DWORD.
        {
            size_t rangeCounterIndex = 0;
            for (const auto& entry : DescriptorSetLayoutEntries)
            {
                size_t descriptorSetLocalBindingIndex = 0;
                for (const auto& binding : entry.layout.bindings)
                {
                    std::visit(
                        [&](auto&& value)
                        {
                            using T = std::remove_cvref_t<decltype(value)>;

                            auto getKey = [&](D3D12_DESCRIPTOR_RANGE_TYPE type) -> DescriptorRangeKey
                            {
                                DescriptorRangeKey descriptorRangeKey;
                                descriptorRangeKey.type = type;
                                descriptorRangeKey.count = value.count;
                                descriptorRangeKey.bindingIndex = value.bindingIndex;
                                descriptorRangeKey.setIndex = entry.setIndex;
                                descriptorRangeKey.flags = D3D12_DESCRIPTOR_RANGE_FLAG_NONE;
                                descriptorRangeKey.offset = 0;

                                return descriptorRangeKey;
                            };

                            auto emplaceOffsetAndCountParameterTable =
                                [&](uint32_t shaderTableIndex, size_t count, uint32_t bindingIndex)
                            {
                                auto& shaderStageBindingsOffset = bindingsSetTableOffset[shaderTableIndex];

                                // in the rhi binding are made like vulkan which means
                                // there cannot have a duplicate binding index within an set
                                shaderStageBindingsOffset.resize(
                                    std::max(static_cast<size_t>(bindingIndex) + 1, shaderStageBindingsOffset.size()));

                                auto& offsetAndCount = shaderStageBindingsOffset[bindingIndex];

                                offsetAndCount.offset = rootParameterTable[shaderTableIndex].size();
                                offsetAndCount.count = count;

                                rootParameterTable[shaderTableIndex].resize(offsetAndCount.offset + count);
                            };

                            auto pushRootParameter = [&](uint32_t shaderTableIndex, uint32_t rangeIndex,
                                                         uint32_t offsetFromEnd, D3D12_SHADER_VISIBILITY visibility)
                            {
                                const uint32_t parameterIndex = static_cast<uint32_t>(parameters.size());

                                RootParameterMapping& mapping =
                                    rootParameterTable[shaderTableIndex]
                                                      [rootParameterTable[shaderTableIndex].size() - offsetFromEnd];

                                mapping.rootParameterIndex = parameterIndex;

                                auto& parameter = parameters.emplace_back();
                                parameter.ShaderVisibility = visibility;

                                rangesBuilder.addReference(parameterIndex, rangeIndex);
                            };

                            if constexpr (std::is_same_v<T, DirectX12::DescriptorSet::SampledTexture>)
                            {
                                // for texture and sampler
                                constexpr uint32_t count = 2;

                                const uint32_t textureRangeIndex = rangesBuilder.getOrCreateRangeIndex(
                                    getKey(D3D12_DESCRIPTOR_RANGE_TYPE::D3D12_DESCRIPTOR_RANGE_TYPE_SRV));

                                const uint32_t samplerRangeIndex = rangesBuilder.getOrCreateRangeIndex(
                                    getKey(D3D12_DESCRIPTOR_RANGE_TYPE::D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER));

                                forEachShaderStage(
                                    value.shaderStageFlag,
                                    [&](TiRHI::ShaderStageFlags flagBit, uint32_t index) -> void
                                    {
                                        const D3D12_SHADER_VISIBILITY visibility = Private::toDirectX12(flagBit);

                                        emplaceOffsetAndCountParameterTable(index, count, value.bindingIndex);
                                        // SRV: second-to-last mapping
                                        pushRootParameter(index, textureRangeIndex, 2u, visibility);

                                        // Sampler: last mapping
                                        pushRootParameter(index, samplerRangeIndex, 1u, visibility);
                                    });
                            }
                            else if constexpr (std::is_same_v<T, DirectX12::DescriptorSet::ConstantBuffer> ||
                                               std::is_same_v<T, DirectX12::DescriptorSet::ReadOnlyBuffer> ||
                                               std::is_same_v<T, DirectX12::DescriptorSet::UnorderedAccessBuffer> ||
                                               std::is_same_v<T, DirectX12::DescriptorSet::UnorderedAccessTexture>)
                            {
                                constexpr uint32_t count = 1;
                                const uint32_t rangeIndex =
                                    rangesBuilder.getOrCreateRangeIndex(getKey(DX12DescriptorType<T>::NativeType));

                                forEachShaderStage(
                                    value.shaderStageFlag,
                                    [&](TiRHI::ShaderStageFlags flagBit, uint32_t index) -> void
                                    {
                                        emplaceOffsetAndCountParameterTable(index, count, value.bindingIndex);

                                        pushRootParameter(index, rangeIndex, 1, Private::toDirectX12(flagBit));
                                    });
                            }
                            else
                            {
                                static_assert(sizeof(T) == 0, "Unsupported binding type");
                            }
                        },
                        binding);
                }
            }
        }

        rangesBuilder.resolve(parameters);

        // Add root paremet type 32 at the end
        if (pushConstant)
        {
            assert(pushConstant->size % sizeof(uint32_t) == 0);

            spaceDescriptor.pushConstantParameterIndex = static_cast<uint32_t>(parameters.size());
            auto& pushConstantParameter = parameters.emplace_back();
            pushConstantParameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
            pushConstantParameter.Constants.ShaderRegister = static_cast<UINT>(PushConstantRegister); // b0
            pushConstantParameter.Constants.RegisterSpace = static_cast<UINT>(PushConstantSpace);
            pushConstantParameter.Constants.Num32BitValues = pushConstant->size; // 16 * 4 = 64 bytes
            pushConstantParameter.ShaderVisibility = std::popcount(static_cast<uint32_t>(pushConstant->flag)) >= 2
                                                         ? D3D12_SHADER_VISIBILITY_ALL
                                                         : Private::toDirectX12(pushConstant->flag);
        }

        D3D12_ROOT_SIGNATURE_DESC1 desc{};
        desc.NumParameters = static_cast<UINT>(parameters.size());
        desc.pParameters = parameters.data();
        desc.Flags = keyView.allowInputAssembler ? D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT
                                                 : D3D12_ROOT_SIGNATURE_FLAG_NONE;

        D3D12_VERSIONED_ROOT_SIGNATURE_DESC versionedDesc{};
        versionedDesc.Version = D3D_ROOT_SIGNATURE_VERSION_1_1;
        versionedDesc.Desc_1_1 = desc;

        MComPtr<ID3DBlob> signature;
        MComPtr<ID3DBlob> errors;

        HRESULT hr = D3D12SerializeVersionedRootSignature(&versionedDesc, &signature, &errors);

        if (FAILED(hr))
        {
            const char* errorMessage =
                errors ? static_cast<const char*>(errors->GetBufferPointer()) : "Unknown root signature error";
            std::wstring wideMessage(errorMessage, errorMessage + std::strlen(errorMessage));
            RHI_LOG_ERROR(std::format(L"Failed to create root signature: {}", std::wstring_view(wideMessage)),
                          RhiApi::DirectX12);

            return nullptr;
        }

        MComPtr<ID3D12RootSignature> rootSignature;

        hr = m_device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(),
                                           IID_PPV_ARGS(&rootSignature));

        if (FAILED(hr))
            return nullptr;

        RootSignatureLayoutKey key = {.descriptorsLayouts = std::vector<DescriptorSet::DescriptorSetLayoutEntry>(
                                          DescriptorSetLayoutEntries.begin(), DescriptorSetLayoutEntries.end()),
                                      .pushConstant = keyView.pushConstant,
                                      .allowInputAssembler = keyView.allowInputAssembler};

        auto rootLayout = std::make_unique<D3D12DescriptorRootSignatureLayout>();
        D3D12DescriptorRootSignatureLayout* result = rootLayout.get();
        result->rootSignature = rootSignature;
        result->spaceDescriptor = std::move(spaceDescriptor);

        m_rootSignatureMap.emplace(std::move(key), std::move(rootLayout));

        return result;
    }

    D3D12DescriptorRootSignatureLayout* DescriptorManager::getEmptyDescriptorRootSignatureLayout()
    {
        return &m_emptyDescriptorRootSignatureLayout;
    }

} // TiRHI::DirectX12::Private
