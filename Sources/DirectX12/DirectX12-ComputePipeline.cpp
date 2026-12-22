#include <DirectX12/DirectX12-ComputePipeline.hpp>

#include <DirectX12/DirectX12-Device.hpp>
#include <DirectX12/Private/DescriptorManager.hpp>

namespace TiRHI::DirectX12
{
    ComputePipeline::ComputePipeline(Device& device)
        : BaseComputePipeline(device)
    {
    }

    ComputePipeline::~ComputePipeline()
    {
        Device::Private::getDeferredDeletionQueue(getDevice())
            .retire(getLastFrameUsed(),
                    [pipelineState = std::move(m_pipelineState)]() mutable { pipelineState.Reset(); });
    }

    bool ComputePipeline::buildImpl()
    {
        auto& descriptorManager = Device::Private::getDescriptorManager(getDevice());
        const auto descriptorSetLayoutEntries = getDescriptorSetLayoutEntries();
        if (!descriptorSetLayoutEntries.empty() || getPushConstant().has_value())
        {
            m_D3D12DescriptorRootSignatureLayout = descriptorManager.getOrCreateD3D12DescriptorRootSignatureLayout(
                descriptorSetLayoutEntries, getPushConstant(), false);
        }
        else
        {
            m_D3D12DescriptorRootSignatureLayout = descriptorManager.getEmptyDescriptorRootSignatureLayout();
        }

        if (!m_D3D12DescriptorRootSignatureLayout)
            return false;

        const BinaryModule* computeModule = nullptr;
        if (!getModule(&computeModule, ShaderStage::Compute))
            return false;

        D3D12_COMPUTE_PIPELINE_STATE_DESC description{};
        description.pRootSignature = m_D3D12DescriptorRootSignatureLayout->rootSignature.Get();
        description.CS = {computeModule->data.get(), computeModule->size};

        const HRESULT result = getDevice().getNativeDevice()->CreateComputePipelineState(
            &description, IID_PPV_ARGS(m_pipelineState.ReleaseAndGetAddressOf()));
        if (FAILED(result))
        {
            RHI_LOG_ERROR(std::format(L"Failed to buid compute pipeline {}", getNameW()), Api);
            return false;
        }
        return true;
    }

} // namespace TiRHI::DirectX12
