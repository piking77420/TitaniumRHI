#include <DirectX12/DirectX12-Sampler.hpp>
#include <DirectX12/DirectX12-Device.hpp>
#include <DirectX12/Private/RhiToDirectX12.hpp>

#include <algorithm>
#include <cmath>

namespace TiRHI::DirectX12
{
    namespace
    {
        bool toDirectX12(Filter filter, D3D12_FILTER_TYPE& outFilter)
        {
            switch (filter)
            {
            case Filter::Nearest:
                outFilter = D3D12_FILTER_TYPE_POINT;
                return true;
            case Filter::Linear:
                outFilter = D3D12_FILTER_TYPE_LINEAR;
                return true;
            default:
                return false;
            }
        }

        bool toDirectX12(SamplerAddressMode addressMode, D3D12_TEXTURE_ADDRESS_MODE& outAddressMode)
        {
            switch (addressMode)
            {
            case SamplerAddressMode::Repeat:
                outAddressMode = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
                return true;
            case SamplerAddressMode::MirroredRepeat:
                outAddressMode = D3D12_TEXTURE_ADDRESS_MODE_MIRROR;
                return true;
            case SamplerAddressMode::ClampToEdge:
                outAddressMode = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
                return true;
            case SamplerAddressMode::ClampToBorder:
                outAddressMode = D3D12_TEXTURE_ADDRESS_MODE_BORDER;
                return true;
            case SamplerAddressMode::MirrorClampToEdge:
                outAddressMode = D3D12_TEXTURE_ADDRESS_MODE_MIRROR_ONCE;
                return true;
            default:
                return false;
            }
        }
    } // namespace

    Sampler::Sampler(Sampler&& other) noexcept
        : Sampler(other.getDevice())
    {
        *this = std::move(other);
    }

    Sampler& Sampler::operator=(Sampler&& other) noexcept
    {
        if (this != &other)
        {
            if (m_samplerCpuHandle)
                Device::Private::getCpuSamplerAllocator(getDevice()).release(*m_samplerCpuHandle);
            BaseSampler::operator=(std::move(other));
            setLastFrameUsed(other.getLastFrameUsed());
            m_samplerCpuHandle = std::exchange(other.m_samplerCpuHandle, std::nullopt);
        }
        return *this;
    }

    Sampler::~Sampler()
    {
        if (m_samplerCpuHandle)
            Device::Private::getCpuSamplerAllocator(getDevice()).release(*m_samplerCpuHandle);
    }

    Sampler::Sampler(Device& device)
        : BaseSampler(device)
    {
    }

    bool Sampler::build()
    {
        if (!getDevice().getNativeDevice())
            return false;

        D3D12_FILTER_TYPE minFilter;
        D3D12_FILTER_TYPE magFilter;
        D3D12_FILTER_TYPE mipFilter;
        D3D12_TEXTURE_ADDRESS_MODE addressModeU;
        D3D12_TEXTURE_ADDRESS_MODE addressModeV;
        D3D12_TEXTURE_ADDRESS_MODE addressModeW;

        if (!toDirectX12(getMinFilter(), minFilter) || !toDirectX12(getMagFilter(), magFilter) ||
            !toDirectX12(getMipMapFilter(), mipFilter) || !toDirectX12(getAddressModeU(), addressModeU) ||
            !toDirectX12(getAddressModeV(), addressModeV) || !toDirectX12(getAddressModeW(), addressModeW))
        {
            RHI_LOG_ERROR(L"Unsupported sampler filter or address mode", RhiApi::DirectX12);
            return false;
        }

        const float maxAnisotropy = getMaxAnisotropy();
        if (getAnisotropyEnabled() && (!std::isfinite(maxAnisotropy) || maxAnisotropy < 1.0f))
        {
            RHI_LOG_ERROR(L"Anisotropic sampler requires a finite maximum anisotropy of at least 1", RhiApi::DirectX12);
            return false;
        }

        if (!m_samplerCpuHandle)
            m_samplerCpuHandle = Device::Private::getCpuSamplerAllocator(getDevice()).create(getDevice());

        if (!m_samplerCpuHandle || !*m_samplerCpuHandle)
            return false;

        D3D12_SAMPLER_DESC samplerDesc{};
        samplerDesc.Filter =
            getAnisotropyEnabled()
                ? D3D12_ENCODE_ANISOTROPIC_FILTER(D3D12_FILTER_REDUCTION_TYPE_STANDARD)
                : D3D12_ENCODE_BASIC_FILTER(minFilter, magFilter, mipFilter, D3D12_FILTER_REDUCTION_TYPE_STANDARD);

        samplerDesc.AddressU = addressModeU;
        samplerDesc.AddressV = addressModeV;
        samplerDesc.AddressW = addressModeW;

        samplerDesc.MipLODBias = getMipLodBias();
        samplerDesc.MaxAnisotropy =
            getAnisotropyEnabled()
                ? static_cast<UINT>(std::clamp(maxAnisotropy, 1.0f, static_cast<float>(D3D12_MAX_MAXANISOTROPY)))
                : 1;

        samplerDesc.ComparisonFunc = DirectX12::Private::toDirectX12(getDepthCompareOp());

        samplerDesc.MinLOD = getMinLod();
        samplerDesc.MaxLOD = getMaxLod() == LodClampNone ? D3D12_FLOAT32_MAX : getMaxLod();

        getDevice().getNativeDevice()->CreateSampler(&samplerDesc, m_samplerCpuHandle->cpuHandle);

        return true;
    }

} // namespace TiRHI::DirectX12
