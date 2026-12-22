#ifndef TITANIUM_DIRECTX12_COMPUTE_PIPELINE_H
#define TITANIUM_DIRECTX12_COMPUTE_PIPELINE_H

#include <Titanium/API.hpp>
#include <Titanium/RHI-SpecialMembers.hpp>
#include <Titanium/RHI-BasePipeline.hpp>
#include <DirectX12/DirectX12-Header.hpp>
#include <DirectX12/DirectX12-DescriptorSet.hpp>
#include <Titanium/Private/FrameTracked.hpp>

namespace TiRHI::DirectX12::Private
{
    class D3D12DescriptorRootSignatureLayout;
}

namespace TiRHI::DirectX12
{
    class Device;

    class TITANIUM_API ComputePipeline : public BaseComputePipeline<ComputePipeline, Device, DescriptorSet>,
                            public TiRHI::Private::FrameTracked<ComputePipeline>
    {
    public:
        static constexpr TiRHI::RhiApi Api = RhiApi::DirectX12;

        ComputePipeline() = delete;
        ~ComputePipeline();
        RHI_MOVE_ONLY(ComputePipeline);
        explicit ComputePipeline(Device& device);

        struct Private
        {
            static DirectX12::Private::D3D12DescriptorRootSignatureLayout*
            getD3D12DescriptorRootSignatureLayout(const ComputePipeline& computePipeline)
            {
                return computePipeline.m_D3D12DescriptorRootSignatureLayout;
            }

            static ID3D12PipelineState* getPipelineState(const ComputePipeline& computePipeline)
            {
                return computePipeline.m_pipelineState.Get();
            }
        };

        bool buildImpl();

    private:
        friend Private;

        DirectX12::Private::D3D12DescriptorRootSignatureLayout* m_D3D12DescriptorRootSignatureLayout{nullptr};
        MComPtr<ID3D12PipelineState> m_pipelineState;
    };

} // namespace TiRHI::DirectX12

#endif // TITANIUM_DIRECTX12_COMPUTE_PIPELINE_H
