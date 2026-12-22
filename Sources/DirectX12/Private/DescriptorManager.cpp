#include <DirectX12/DirectX12-Device.hpp>
#include <DirectX12/DirectX12-Texture.hpp>
#include <DirectX12/DirectX12-Sampler.hpp>
#include <bit>
#include <type_traits>
#include <DirectX12/Private/DescriptorManager.hpp>
#include <DirectX12/Private/RhiToDirectX12.hpp>

namespace TiRHI::DirectX12::Private
{
    template<typename Resource>
    std::optional<DescriptorHandle> DescriptorManager::createTable(Device& device,
                                                                   const std::vector<Resource*>& resources)
    {
        for (auto* resource : resources)
            if (!resource || !resource->getCpuHandle())
                return std::nullopt;

        auto& allocator = std::is_same_v<Resource, Sampler> ? Device::Private::getDescriptorAllocatorSampler(device)
                                                            : Device::Private::getDescriptorAllocatorCbvSrvUav(device);
        auto table = allocator.create(device, static_cast<uint32_t>(resources.size()));
        if (!table)
        {
            RHI_LOG_ERROR(L"Failed to allocate descriptor table", RhiApi::DirectX12);
            return std::nullopt;
        }

        const D3D12_DESCRIPTOR_HEAP_TYPE type = allocator.getDescriptorHeapType();
        const UINT stride = m_device->GetDescriptorHandleIncrementSize(type);
        D3D12_CPU_DESCRIPTOR_HANDLE destination = table->cpuHandle;
        for (auto* resource : resources)
        {
            m_device->CopyDescriptorsSimple(1, destination, resource->getCpuHandle()->cpuHandle, type);
            destination.ptr += stride;
        }
        return table;
    }

    template std::optional<DescriptorHandle> DescriptorManager::createTable(Device&, const std::vector<Texture*>&);

    template std::optional<DescriptorHandle> DescriptorManager::createTable(Device&, const std::vector<Sampler*>&);

    template<typename T>
    struct DX12DescriptorType;

    template<>
    struct DX12DescriptorType<DescriptorSet::SampledImage>
    {
        static constexpr D3D12_DESCRIPTOR_RANGE_TYPE NativeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    };

    template<>
    struct DX12DescriptorType<DescriptorSet::SamplerBinding>
    {
        static constexpr D3D12_DESCRIPTOR_RANGE_TYPE NativeType = D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER;
    };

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

    bool DescriptorManager::build(const Device& device)
    {
        m_device = device.getNativeDevice().Get();
        if (!m_device)
            return false;

        m_heapIndexingFlags = D3D12_ROOT_SIGNATURE_FLAG_NONE;
        if (device.isUsing(AdapterFeatures::BindlessSet))
        {
            m_heapIndexingFlags = D3D12_ROOT_SIGNATURE_FLAG_CBV_SRV_UAV_HEAP_DIRECTLY_INDEXED |
                                  D3D12_ROOT_SIGNATURE_FLAG_SAMPLER_HEAP_DIRECTLY_INDEXED;
        }

        D3D12_ROOT_SIGNATURE_DESC rootDesc{};
        rootDesc.NumParameters = 0;
        rootDesc.pParameters = nullptr;
        rootDesc.NumStaticSamplers = 0;
        rootDesc.pStaticSamplers = nullptr;
        rootDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT | m_heapIndexingFlags;

        MComPtr<ID3DBlob> signatureBlob;
        MComPtr<ID3DBlob> errorBlob;

        HRESULT hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signatureBlob, &errorBlob);
        if (FAILED(hr))
        {
            RHI_LOG_ERROR(L"Failed to serialize empty root signature", RhiApi::DirectX12);
            return false;
        }

        hr = m_device->CreateRootSignature(0, signatureBlob->GetBufferPointer(), signatureBlob->GetBufferSize(),
                                           IID_PPV_ARGS(&m_emptyDescriptorRootSignatureLayout.rootSignature));
        if (FAILED(hr))
        {
            RHI_LOG_ERROR(L"Failed to create empty root signature", RhiApi::DirectX12);
            return false;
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

        // we need an builder since parameter.DescriptorTable.pDescriptorRanges take an ptr
        // if we give an an vector and the vector realloc all previous paramets
        // parameter.DescriptorTable.pDescriptorRanges would be invalid RangeBuilder keep track of reference and later
        // resolve parameters and writte correct ptr
        RangeBuilder rangesBuilder;
        std::vector<DescriptorSetMapping> sets;
        uint32_t pushConstantParameterIndex = 0;
        std::vector<D3D12_ROOT_PARAMETER1> parameters;

        for (const auto& entry : DescriptorSetLayoutEntries)
        {
            if (entry.setIndex >= sets.size())
                sets.resize(static_cast<size_t>(entry.setIndex) + 1);

            auto& set = sets[entry.setIndex];
            set.layoutHash = entry.layout.cachedHash;
            set.bindings.resize(entry.layout.bindings.size());

            for (const auto& binding : entry.layout.bindings)
            {
                std::visit(
                    [&](const auto& value)
                    {
                        using T = std::remove_cvref_t<decltype(value)>;
                        if (!value.count)
                            return;

                        forEachShaderStage(
                            value.shaderStageFlag,
                            [&](ShaderStageFlags stage, uint32_t index)
                            {
                                set.bindings[value.bindingIndex][index] = static_cast<uint32_t>(parameters.size());
                                const auto range = rangesBuilder.getOrCreateRangeIndex(
                                    {DX12DescriptorType<T>::NativeType, value.count, value.bindingIndex, entry.setIndex,
                                     D3D12_DESCRIPTOR_RANGE_FLAG_NONE, 0});
                                rangesBuilder.addReference(static_cast<uint32_t>(parameters.size()), range);
                                parameters.emplace_back().ShaderVisibility = Private::toDirectX12(stage);
                            });
                    },
                    binding);
            }
        }

        rangesBuilder.resolve(parameters);

        // Each descriptor table costs one DWORD. The RHI reports push constant sizes in bytes.
        const UINT constantCount = pushConstant ? pushConstant->size / sizeof(uint32_t) : 0;
        if (pushConstant && (!constantCount || pushConstant->size % sizeof(uint32_t) != 0))
        {
            RHI_LOG_ERROR(L"Push constants must contain a nonzero multiple of four bytes", RhiApi::DirectX12);
            return nullptr;
        }
        if (parameters.size() + constantCount > D3D12_MAX_ROOT_COST)
        {
            RHI_LOG_ERROR(std::format(L"Root signature exceeds {} DWORDs ({} tables, {} constants)",
                                      D3D12_MAX_ROOT_COST, parameters.size(), constantCount),
                          RhiApi::DirectX12);
            return nullptr;
        }

        if (pushConstant)
        {
            pushConstantParameterIndex = static_cast<uint32_t>(parameters.size());
            auto& pushConstantParameter = parameters.emplace_back();
            pushConstantParameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
            pushConstantParameter.Constants.ShaderRegister = static_cast<UINT>(PushConstantRegister); // b0
            pushConstantParameter.Constants.RegisterSpace = static_cast<UINT>(PushConstantSpace);
            pushConstantParameter.Constants.Num32BitValues = constantCount;

            // if there is multiple state mark as D3D12_SHADER_VISIBILITY_ALL ...
            pushConstantParameter.ShaderVisibility = std::popcount(static_cast<uint32_t>(pushConstant->flag)) >= 2
                                                         ? D3D12_SHADER_VISIBILITY_ALL
                                                         : Private::toDirectX12(pushConstant->flag);
        }

        D3D12_ROOT_SIGNATURE_DESC1 desc{};
        desc.NumParameters = static_cast<UINT>(parameters.size());
        desc.pParameters = parameters.data();
        desc.Flags = keyView.allowInputAssembler ? D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT
                                                 : D3D12_ROOT_SIGNATURE_FLAG_NONE;
        desc.Flags |= m_heapIndexingFlags;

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
        result->sets = std::move(sets);
        result->pushConstantParameterIndex = pushConstantParameterIndex;

        m_rootSignatureMap.emplace(std::move(key), std::move(rootLayout));

        return result;
    }

    D3D12DescriptorRootSignatureLayout* DescriptorManager::getEmptyDescriptorRootSignatureLayout()
    {
        return &m_emptyDescriptorRootSignatureLayout;
    }

} // TiRHI::DirectX12::Private
