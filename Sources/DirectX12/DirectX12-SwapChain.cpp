#include <DirectX12/DirectX12-SwapChain.hpp>

#include <format>
#include <Titanium/Log.hpp>

#include <DirectX12/DirectX12-Device.hpp>
#include <DirectX12/DirectX12-RHI.hpp>
#include <DirectX12/DirectX12-Surface.hpp>
#include <DirectX12/DirectX12-RenderPassDescriptor.hpp>
#include <DirectX12/DirectX12-RenderTargets.hpp>
#include <DirectX12/Private/RhiToDirectX12.hpp>

namespace TiRHI::DirectX12
{
    SwapChain::SwapChain(Device& device)
        : BaseSwapChain(device)
    {
    }

    SwapChain::~SwapChain()
    {
    }

    bool SwapChain::build(Surface& surface)
    {
        return createSwapChain(surface);
    }

    AcquiredFrame SwapChain::acquireNextImage()
    {
        // Update frame index.
        m_swapchainFrameIndex = m_swapchain->GetCurrentBackBufferIndex();
        return AcquiredFrame(true, m_swapchain.Get(), m_vsync);
    }

    bool SwapChain::recreateSwapChain(Surface& surface)
    {
        // ResizeBuffers requires all references to the existing swapchain backbuffers
        // to be released. We must first wait for the GPU to finish using them, then
        // destroy their texture wrappers immediately (without deferred deletion).
        // Otherwise, outstanding references would cause ResizeBuffers to fail.

        // Wait until the GPU has finished using the backbuffers.
        // TODO wait present queue
        getDevice().wait();

        // Release references to the swapchain images.
        m_textures.clear();

        // Resize the swapchain.
        const HRESULT hr = m_swapchain->ResizeBuffers(getImageCount(), getWidth(), getHeight(),
                                                      DirectX12::Private::toDirectX12(getFormat()), 0);

        if (FAILED(hr))
        {
            RHI_LOG_FATAL(std::format(L"ResizeBuffers failed: {}", hr), RhiApi::DirectX12);

            return false;
        }

        m_swapchainFrameIndex = m_swapchain->GetCurrentBackBufferIndex();

        return queryBuffer() && createRenderTarget();
    }

    bool SwapChain::createSwapChain(Surface& surface)
    {
        if (!getRHI().getNativeFactory())
        {
            RHI_LOG_FATAL(L"device.getFactory() was null when SwapChain::create", RhiApi::DirectX12);
            return false;
        }

        if (surface.getWindowHandle() == nullptr)
        {
            RHI_LOG_FATAL(L"windowHandle was null when SwapChain::create", RhiApi::DirectX12);
            return false;
        }

        const DXGI_SWAP_CHAIN_DESC1 desc{
            .Width = getWidth(),
            .Height = getHeight(),
            .Format = DirectX12::Private::toDirectX12(getFormat()),
            .Stereo = false,
            .SampleDesc = {.Count = 1, .Quality = 0},
            .BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT,
            .BufferCount = getImageCount(),
            .Scaling = DXGI_SCALING_STRETCH,
            .SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD,
            .AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED,
            .Flags = 0,
        };

        MComPtr<IDXGISwapChain1> swapchain1;
        const HRESULT hrSwapChainCreated = getRHI().getNativeFactory()->CreateSwapChainForHwnd(
            getDevice().getNativeGraphicQueue().Get(), reinterpret_cast<HWND>(surface.getWindowHandle()), &desc,
            nullptr, nullptr, &swapchain1);

        std::string_view name = getName();
        if (!name.empty())
            swapchain1->SetPrivateData(WKPDID_D3DDebugObjectName, static_cast<UINT>(name.size()), name.data());

        if (FAILED(hrSwapChainCreated))
        {
            RHI_LOG_ERROR(std::format(L"Create SwapChain failed!\nError Code: {}", hrSwapChainCreated),
                          RhiApi::DirectX12);

            return false;
        }
        else
        {
            RHI_LOG_INFO(std::format(L"Create SwapChain success\nHandle: {}, Name: {}.", hrSwapChainCreated,
                                     std::wstring(name.begin(), name.end())),
                         RhiApi::DirectX12);
        }

        const HRESULT hrSwapChainCast = swapchain1.As(&m_swapchain);
        if (FAILED(hrSwapChainCast))
        {
            RHI_LOG_ERROR(std::format(L"SwapChain cast failed! \n Error Code: {}", hrSwapChainCast), RhiApi::DirectX12);
        }

        return queryBuffer() && createRenderPassDescriptor() && createRenderTarget();
    }

    bool SwapChain::queryBuffer()
    {
        m_textures.clear();
        m_textures.reserve(getImageCount());
        for (uint32_t i = 0; i < getImageCount(); ++i)
        {
            MComPtr<ID3D12Resource> image;
            const HRESULT hrSwapChainGetBuffer = m_swapchain->GetBuffer(i, IID_PPV_ARGS(&image));
            if (FAILED(hrSwapChainGetBuffer))
            {
                RHI_LOG_ERROR(
                    std::format(L"Get SwapChain Buffer {} failed! \n Error Code: {}", i, hrSwapChainGetBuffer),
                    RhiApi::DirectX12);
                return false;
            }
            else
            {
                auto& texture =
                    m_textures.emplace_back(getDevice())
                        .setFlags(TextureFlags::RenderTarget); // Had to do this in order to create rtv handle
                texture.setName("SwapchainBackBuffer [" + std::to_string(i) + "]").setFormat(getFormat());
                Texture::Private::build(texture, image);

                RHI_LOG_INFO(std::format(L"Get SwapChain Buffer [%1] success.\n handle: {}, name: {}", i,
                                         texture.getNameW(), static_cast<void*>(Texture::Private::getImage(texture))),
                             RhiApi::DirectX12);
            }
        }

        return true;
    }

    bool SwapChain::createRenderTarget()
    {
        m_renderTargets.clear();
        m_renderTargets.reserve(m_textures.size());
        for (UINT i = 0; i < m_textures.size(); ++i)
        {
            auto& currentRenderTarget = m_renderTargets.emplace_back(getDevice());
            currentRenderTarget.setWidth(getWidth())
                .setHeight(getHeight())
                .setName(std::format("SwapChain Rendertarget {}", i))
                .setRenderPassDescriptor(&m_renderPassDescriptor);
            currentRenderTarget.bindColorAttachement(m_textures[i], 0);

            if (!currentRenderTarget.build())
            {
                RHI_LOG_ERROR(L"Failed to build render targets of swapChain image", RhiApi::DirectX12);
            }
        }

        return true;
    }

    const RenderTargets& SwapChain::getCurrentRenderTargets() const
    {
        return m_renderTargets[m_swapchainFrameIndex];
    }

    RenderTargets& SwapChain::getCurrentRenderTargets()
    {
        return m_renderTargets[m_swapchainFrameIndex];
    }

    const Texture& SwapChain::getCurrentSwapChainTexture() const
    {
        return m_textures[m_swapchainFrameIndex];
    }

    Texture& SwapChain::getCurrentSwapChainTexture()
    {
        return m_textures[m_swapchainFrameIndex];
    }

} // namespace TiRHI::DirectX12
