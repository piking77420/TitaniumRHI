#include <DirectX12/DirectX12-Texture.hpp>

#include <Titanium/Log.hpp>

#include <DirectX12/DirectX12-RHI.hpp>
#include <DirectX12/Private/RhiToDirectX12.hpp>

namespace TiRHI::DirectX12
{
    static Private::DescriptorAllocator& getAttachmentAllocator(Device& device, bool isDepth)
    {
        return isDepth ? Device::Private::getDescriptorAllocatorDsv(device)
                       : Device::Private::getDescriptorAllocatorRTV(device);
    }

    Texture::Texture(Device& device)
        : BaseTexture(device)
    {
    }

    Texture::Texture(Texture&& other) noexcept
        : Texture(other.getDevice())
    {
        *this = std::move(other);
    }

    Texture& Texture::operator=(Texture&& other) noexcept
    {
        if (this != &other)
        {
            release();
            BaseTexture::operator=(std::move(other));
            setLastFrameUsed(other.getLastFrameUsed());
            m_image = std::move(other.m_image);
            m_allocation = std::move(other.m_allocation);
            m_renderTargetView = std::exchange(other.m_renderTargetView, std::nullopt);
            m_cpuImageHandle = std::exchange(other.m_cpuImageHandle, std::nullopt);
            m_shaderRenderView = std::exchange(other.m_shaderRenderView, std::nullopt);
            m_unorderedAccessView = std::exchange(other.m_unorderedAccessView, std::nullopt);
        }
        return *this;
    }

    Texture::~Texture()
    {
        release();
    }

    void Texture::release()
    {
        if (!m_image && !m_allocation)
            return;
        // Can be done imiditaly since cpu only
        if (m_cpuImageHandle)
            Device::Private::getCpuImageAllocator(getDevice()).release(*m_cpuImageHandle);

        if (m_allocation)
        {
            auto& deferredDestroy = Device::Private::getDeferredDeletionQueue(getDevice());
            deferredDestroy.retire(
                getLastFrameUsed(),
                [device = &getDevice(), image = std::move(m_image), alloc = std::move(m_allocation),
                 isDepth = isDepthFormat(getFormat()),
                 renderTargetView = std::exchange(m_renderTargetView, std::nullopt),
                 shaderRenderView = std::exchange(m_shaderRenderView, std::nullopt),
                 unorderedAccessView = std::exchange(m_unorderedAccessView, std::nullopt)]() mutable
                {
                    if (renderTargetView)
                    {
                        getAttachmentAllocator(*device, isDepth).release(*renderTargetView);
                    }

                    if (shaderRenderView)
                    {
                        Device::Private::getDescriptorAllocatorCbvSrvUav(*device).release(*shaderRenderView);
                    }

                    if (unorderedAccessView)
                    {
                        Device::Private::getDescriptorAllocatorCbvSrvUav(*device).release(*unorderedAccessView);
                    }

                    if (alloc)
                        alloc.Reset();

                    if (image)
                        image.Reset();
                });
        }
        else // Swapchain images must be released immediately before resizing the swapchain.
             // See SwapChain::recreate() for synchronization details.
        {
            if (m_renderTargetView)
            {
                getAttachmentAllocator(getDevice(), isDepthFormat(getFormat())).release(*m_renderTargetView);
                m_renderTargetView.reset();
            }

            if (m_shaderRenderView)
            {
                Device::Private::getDescriptorAllocatorCbvSrvUav(getDevice()).release(*m_shaderRenderView);
                m_shaderRenderView.reset();
            }

            m_allocation.Reset();
            if (m_image)
                m_image.Reset();
        }
    };

    bool Texture::build()
    {
        if (!onBuild())
            return false;

        D3D12MA::ALLOCATION_DESC allocDesc = {};
        allocDesc.HeapType = D3D12_HEAP_TYPE_DEFAULT;

        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = static_cast<UINT64>(getWidth());
        desc.Height = static_cast<UINT64>(getHeight());
        desc.DepthOrArraySize = getLayer();
        desc.MipLevels = getLevel();
        desc.Format = DirectX12::Private::toDirectX12(getFormat());
        desc.SampleDesc.Count = 1;
        desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        desc.Flags = DirectX12::Private::textureFlagtoDirectX12(getFlags(), getFormat());

        D3D12MA::Allocator& allocator = Device::Private::getAllocator(getDevice());

        D3D12_CLEAR_VALUE optimizedClearValue{};
        const D3D12_CLEAR_VALUE* optimizedClearValuePtr = nullptr;
        if ((getFlags() & TextureFlags::RenderTarget) != TextureFlags::None)
        {
            optimizedClearValue.Format = desc.Format;
            if (isDepthFormat(getFormat()))
            {
                optimizedClearValue.DepthStencil.Depth = 1.0f;
                optimizedClearValue.DepthStencil.Stencil = 0;
            }
            else
            {
                optimizedClearValue.Color[0] = 0.0f;
                optimizedClearValue.Color[1] = 0.0f;
                optimizedClearValue.Color[2] = 0.0f;
                optimizedClearValue.Color[3] = 0.0f;
            }
            optimizedClearValuePtr = &optimizedClearValue;
        }

        const HRESULT hr = allocator.CreateResource(&allocDesc, &desc, D3D12_RESOURCE_STATE_COMMON,
                                                    optimizedClearValuePtr, m_allocation.ReleaseAndGetAddressOf(),
                                                    IID_PPV_ARGS(m_image.ReleaseAndGetAddressOf()));

        if (FAILED(hr))
        {
            RHI_LOG_ERROR(std::format(L"Faile to create texture {}", getNameW()), RhiApi::DirectX12);
            return false;
        }

        const std::wstring name = getNameW();
        m_allocation->GetResource()->SetName(name.c_str());

        return m_image && createHandle();
    }

    bool Texture::build(MComPtr<ID3D12Resource> image)
    {
        if (!onBuild())
            return false;

        m_image = image;
        const std::wstring name = getNameW();
        m_image->SetName(name.data());

        return m_image && createHandle();
    }

    bool Texture::createHandle()
    {
        bool isOk = true;
        auto& device = getDevice();
        MComPtr<ID3D12Device> nativeDevice = device.getNativeDevice();
        const UINT descriptorStrideCBV_SRV_UAV =
            nativeDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        const bool isDepth = isDepthFormat(getFormat());
        const uint32_t subResourceCount = getLayer() * getLevel();
        const D3D12_RESOURCE_DESC resourceDesc = m_image->GetDesc();
        const bool generateMipmaps = (getFlags() & TextureFlags::GenerateMipmaps) != TextureFlags::None;

        if ((getFlags() & TextureFlags::RenderTarget) != TextureFlags::None)
        {
            m_renderTargetView = getAttachmentAllocator(device, isDepth).create(device);
            if (!m_renderTargetView)
                return false;

            if (isDepth)
            {
                D3D12_DEPTH_STENCIL_VIEW_DESC desc{};
                desc.Format = DirectX12::Private::toDirectX12(getFormat());
                desc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
                nativeDevice->CreateDepthStencilView(m_image.Get(), &desc, m_renderTargetView->cpuHandle);
            }
            else
            {
                D3D12_RENDER_TARGET_VIEW_DESC desc{};
                desc.Format = DirectX12::Private::toDirectX12(getFormat());
                desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
                nativeDevice->CreateRenderTargetView(m_image.Get(), &desc, m_renderTargetView->cpuHandle);
            }
        }

        const bool sampled = (getFlags() & TextureFlags::ShaderResource) != TextureFlags::None;
        if (sampled || generateMipmaps)
        {
            D3D12_SHADER_RESOURCE_VIEW_DESC desc{};
            desc.Format = isDepth ? DirectX12::Private::toDirectX12SRVFormat(getFormat())
                                  : DirectX12::Private::toDirectX12(getFormat());
            desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;

            if (sampled)
            {
                m_cpuImageHandle = Device::Private::getCpuImageAllocator(device).create(device);
                if (!m_cpuImageHandle)
                    return false;

                desc.Texture2D.MipLevels = resourceDesc.MipLevels;
                nativeDevice->CreateShaderResourceView(m_image.Get(), &desc, m_cpuImageHandle->cpuHandle);
            }

            // Mip generation binds these individual views directly.
            if (generateMipmaps)
            {
                m_shaderRenderView =
                    Device::Private::getDescriptorAllocatorCbvSrvUav(device).create(device, resourceDesc.MipLevels);
                if (!m_shaderRenderView)
                    return false;

                auto destination = m_shaderRenderView->cpuHandle;
                desc.Texture2D.MipLevels = 1;
                for (UINT mip = 0; mip < resourceDesc.MipLevels; ++mip)
                {
                    desc.Texture2D.MostDetailedMip = mip;
                    nativeDevice->CreateShaderResourceView(m_image.Get(), &desc, destination);
                    destination.ptr += descriptorStrideCBV_SRV_UAV;
                }
            }
        }

        if ((getFlags() & TextureFlags::UnorderedAccess) != TextureFlags::None ||
            (getFlags() & TextureFlags::GenerateMipmaps) !=
                TextureFlags::None) // we need uav because there is no blit cmd in d3d12 so generate mip map is emulated
        {
            m_unorderedAccessView =
                Device::Private::getDescriptorAllocatorCbvSrvUav(device).create(device, subResourceCount);

            if (m_unorderedAccessView)
            {
                D3D12_CPU_DESCRIPTOR_HANDLE cpuHandle = m_unorderedAccessView->cpuHandle;

                D3D12_UNORDERED_ACCESS_VIEW_DESC desc{};
                desc.Format = DirectX12::Private::toDirectX12(getFormat());
                desc.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
                desc.Texture2D.PlaneSlice = 0;

                for (UINT mip = 0; mip < resourceDesc.MipLevels; ++mip)
                {
                    desc.Texture2D.MipSlice = mip;
                    nativeDevice->CreateUnorderedAccessView(m_image.Get(), nullptr, &desc, cpuHandle);
                    cpuHandle.ptr += descriptorStrideCBV_SRV_UAV;
                }
            }
            else
            {
                isOk = false;
            }
        }

        return isOk;
    }

} // namespace TiRHI::DirectX12
