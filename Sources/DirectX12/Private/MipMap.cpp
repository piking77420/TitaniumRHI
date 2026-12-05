#include <DirectX12/Private/MipMap.hpp>
#include <DirectX12/DirectX12-Texture.hpp>
#include <Titanium/Log.hpp>

#include <d3dcompiler.h>
#include <utility>

// Shader adapted from https://slindev.com/d3d12-texture-mipmap-generation/
namespace
{
    static constexpr UINT localSize = 8;
    constexpr char mipMapShader[] = R"hlsl(
Texture2D<float4> SrcTexture : register(t0);
RWTexture2D<float4> DstTexture : register(u0);
SamplerState BilinearClamp : register(s0);

[numthreads(8, 8, 1)]
void GenerateMipMaps(uint3 dispatchId : SV_DispatchThreadID)
{
    uint width, height;
    DstTexture.GetDimensions(width, height);

    if (dispatchId.x >= width || dispatchId.y >= height)
        return;

    const float2 uv = (float2(dispatchId.xy) + 0.5) / float2(width, height);
    DstTexture[dispatchId.xy] = SrcTexture.SampleLevel(BilinearClamp, uv, 0);
}
)hlsl";

    // This shader uses float views of a single-plane, typed resource.
    bool isMipMapFormat(DXGI_FORMAT format)
    {
        switch (format)
        {
        case DXGI_FORMAT_R8_UNORM:
        case DXGI_FORMAT_R8G8_UNORM:
        case DXGI_FORMAT_R8G8B8A8_UNORM:
        case DXGI_FORMAT_R10G10B10A2_UNORM:
        case DXGI_FORMAT_R11G11B10_FLOAT:
        case DXGI_FORMAT_R16_FLOAT:
        case DXGI_FORMAT_R16G16_FLOAT:
        case DXGI_FORMAT_R16G16B16A16_FLOAT:
        case DXGI_FORMAT_R32_FLOAT:
        case DXGI_FORMAT_R32G32_FLOAT:
        case DXGI_FORMAT_R32G32B32A32_FLOAT:
            return true;
        default:
            return false;
        }
    }

    void transitionMip(ID3D12GraphicsCommandList4& cmdList, ID3D12Resource& resource, UINT mip,
                       D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after)
    {
        if (before == after)
            return;

        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition = {&resource, mip, before, after};
        cmdList.ResourceBarrier(1, &barrier);
    }
}

namespace TiRHI::DirectX12::Private
{
    using Microsoft::WRL::ComPtr;

    bool MipMapGeneratorResource::build(ID3D12Device& device)
    {
        D3D12_DESCRIPTOR_RANGE1 ranges[2]{};
        ranges[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        ranges[0].NumDescriptors = 1;
        ranges[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
        ranges[1].NumDescriptors = 1;

        D3D12_ROOT_PARAMETER1 parameters[2]{};
        for (UINT i = 0; i < 2; ++i)
        {
            parameters[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
            parameters[i].DescriptorTable = {1, &ranges[i]};
            parameters[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
        }

        D3D12_STATIC_SAMPLER_DESC sampler{};
        sampler.Filter = D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT;
        sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.MaxAnisotropy = 1;
        sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        sampler.MaxLOD = D3D12_FLOAT32_MAX;
        sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

        D3D12_VERSIONED_ROOT_SIGNATURE_DESC rootDesc{};
        rootDesc.Version = D3D_ROOT_SIGNATURE_VERSION_1_1;
        rootDesc.Desc_1_1 = {2, parameters, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_NONE};

        ComPtr<ID3DBlob> signature;
        ComPtr<ID3DBlob> error;
        if (FAILED(D3D12SerializeVersionedRootSignature(&rootDesc, signature.GetAddressOf(), error.GetAddressOf())))
        {
            if (error)
                OutputDebugStringA(static_cast<const char*>(error->GetBufferPointer()));
            return false;
        }

        ComPtr<ID3D12RootSignature> rootSignature;
        if (FAILED(device.CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(),
                                              IID_PPV_ARGS(rootSignature.GetAddressOf()))))
        {
            return false;
        }

        ComPtr<ID3DBlob> shader;
        if (FAILED(D3DCompile(mipMapShader, sizeof(mipMapShader) - 1, "MipMap", nullptr, nullptr, "GenerateMipMaps",
                              "cs_5_0", 0, 0, shader.GetAddressOf(), error.ReleaseAndGetAddressOf())))
        {
            if (error)
                OutputDebugStringA(static_cast<const char*>(error->GetBufferPointer()));
            return false;
        }

        D3D12_COMPUTE_PIPELINE_STATE_DESC psoDesc{};
        psoDesc.pRootSignature = rootSignature.Get();
        psoDesc.CS = {shader->GetBufferPointer(), shader->GetBufferSize()};

        ComPtr<ID3D12PipelineState> pso;
        if (FAILED(device.CreateComputePipelineState(&psoDesc, IID_PPV_ARGS(pso.GetAddressOf()))))
            return false;

        m_rootSignature = std::move(rootSignature);
        m_computePso = std::move(pso);
        return true;
    }

    bool MipMapGeneratorResource::record(ID3D12Device& device, ID3D12GraphicsCommandList4& cmdList, Texture& texture,
                                         std::span<const D3D12_RESOURCE_STATES> initialStates,
                                         D3D12_RESOURCE_STATES finalState) const
    {
        ID3D12Resource* resource = Texture::Private::getImage(texture);
        if (!resource)
            return false;

        const D3D12_RESOURCE_DESC desc = resource->GetDesc();
        const UINT mipCount = desc.MipLevels;
        if (mipCount <= 1)
            return true;

        if (initialStates.size() != mipCount)
        {
            RHI_LOG_FATAL(std::format(L"Texture {} : Mip map generator initialStates and mipMapCOunt missmatch",
                                      texture.getNameW()),
                          RhiApi::DirectX12);
            return false;
        }

        if (desc.DepthOrArraySize != 1)
        {
            RHI_LOG_FATAL(L"Dont support for texture wih layer", RhiApi::DirectX12);
            return false;
        }

        if (desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D)
        {
            RHI_LOG_FATAL(L"Only support for texture2D", RhiApi::DirectX12);
            return false;
        }

        if (!(desc.Flags & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS))
        {
            RHI_LOG_FATAL(
                std::format(L"Texture {} : Mip map generator texture must suppot unorder access", texture.getNameW()),
                RhiApi::DirectX12);
            return false;
        }

        const auto listType = cmdList.GetType();
        if ((listType != D3D12_COMMAND_LIST_TYPE_DIRECT && listType != D3D12_COMMAND_LIST_TYPE_COMPUTE) ||
            !m_rootSignature || !m_computePso || initialStates.size() != mipCount || desc.SampleDesc.Count != 1 ||
            (desc.Flags & D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE) || !isMipMapFormat(desc.Format))
        {
            return false;
        }

        D3D12_FEATURE_DATA_FORMAT_SUPPORT support{};
        support.Format = desc.Format;
        if (FAILED(device.CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT, &support, sizeof(support))) ||
            !(support.Support1 & D3D12_FORMAT_SUPPORT1_SHADER_SAMPLE) ||
            !(support.Support1 & D3D12_FORMAT_SUPPORT1_TYPED_UNORDERED_ACCESS_VIEW) ||
            !(support.Support2 & D3D12_FORMAT_SUPPORT2_UAV_TYPED_STORE))
        {
            return false;
        }

        const auto& srvDescriptorHandle = Texture::Private::getShaderRenderViewHandle(texture);
        const auto& uavDescriptorHandle = Texture::Private::getUnorderedAccessView(texture);
        if (!srvDescriptorHandle || !*srvDescriptorHandle || !uavDescriptorHandle || !*uavDescriptorHandle)
            return false;

        const UINT descriptorStride = device.GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

        // TODO check if is dangerous with rhi command list record state
        cmdList.SetComputeRootSignature(m_rootSignature.Get());
        cmdList.SetPipelineState(m_computePso.Get());

        constexpr D3D12_RESOURCE_STATES srvState = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
        constexpr D3D12_RESOURCE_STATES uavState = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;

        for (UINT srcMip = 0; srcMip + 1 < mipCount; srcMip++)
        {
            const UINT dstMip = srcMip + 1;

            const auto srcBefore = srcMip == 0 ? initialStates[0] : uavState;
            transitionMip(cmdList, *resource, srcMip, srcBefore, srvState);
            // If the previous sub resource was un UAV
            // we instead put an D3D12_RESOURCE_BARRIER_TYPE_UAV wich is different of
            // D3D12_RESOURCE_BARRIER_TYPE_TRANSITION that allow the previous UAV operation to be visible
            // for instance drawing an rasterize triangle before
            if (initialStates[dstMip] == uavState)
            {
                D3D12_RESOURCE_BARRIER barrier{};
                barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
                barrier.UAV.pResource = resource;
                cmdList.ResourceBarrier(1, &barrier);
            }
            else
            {
                transitionMip(cmdList, *resource, dstMip, initialStates[dstMip], uavState);
            }

            D3D12_GPU_DESCRIPTOR_HANDLE srvGpuHandle = srvDescriptorHandle->gpuHandle;
            srvGpuHandle.ptr += static_cast<UINT64>(descriptorStride) * (srcMip + 1);
            cmdList.SetComputeRootDescriptorTable(0, srvGpuHandle);

            D3D12_GPU_DESCRIPTOR_HANDLE uavGpuHandle = uavDescriptorHandle->gpuHandle;
            uavGpuHandle.ptr += static_cast<UINT64>(descriptorStride) * dstMip;
            cmdList.SetComputeRootDescriptorTable(1, uavGpuHandle);

            const UINT width = static_cast<UINT>(desc.Width) > 1 ? static_cast<UINT>(desc.Width) / 2 : 1;
            const UINT height = static_cast<UINT>(desc.Height) > 1 ? static_cast<UINT>(desc.Height) / 2 : 1;
            cmdList.Dispatch(width ? (width + localSize - 1) / localSize : 1,
                             height ? (height + localSize - 1) / localSize : 1, 1);
        }

        for (UINT mip = 0; mip < mipCount; mip++)
        {
            const D3D12_RESOURCE_STATES before = mip + 1 == mipCount ? uavState : srvState;
            transitionMip(cmdList, *resource, mip, before, finalState);
        }

        return true;
    }
}
