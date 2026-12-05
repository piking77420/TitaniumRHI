#pragma once

#include <d3d12.h>
#include <span>
#include <wrl/client.h>

namespace TiRHI::DirectX12
{
    class Texture;
}

namespace TiRHI::DirectX12::Private
{

    class MipMapGeneratorResource
    {
    public:
        [[nodiscard]] bool build(ID3D12Device& device);

        // Records on an open direct or compute list. initialStates is indexed
        // by mip. finalState must be valid for the resource and list type.
        // On success the caller updates its state tracker and rebinds any
        // descriptor heaps or compute state it needs for subsequent commands.
        // A single-mip texture returns true without recording or changing state.
        // Pass a fresh recording, or reset it after its GPU work completes.
        [[nodiscard]] bool record(ID3D12Device& device, ID3D12GraphicsCommandList4& cmdList, Texture& texture,
                                  std::span<const D3D12_RESOURCE_STATES> initialStates,
                                  D3D12_RESOURCE_STATES finalState) const;

    private:
        Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> m_computePso;
    };
}
