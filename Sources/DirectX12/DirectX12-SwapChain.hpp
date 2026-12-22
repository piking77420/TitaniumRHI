#ifndef TITANIUM_DIRECTX12_SWAPCHAIN_H
#define TITANIUM_DIRECTX12_SWAPCHAIN_H

#include <Titanium/API.hpp>
#include <Titanium/RHI-SpecialMembers.hpp>
#include <array>

#include <d3d12.h>
#include <dxgi1_4.h>
#include <Titanium/RHI-BaseSwapChain.hpp>
#include <DirectX12/DirectX12-Header.hpp>
#include <DirectX12/DirectX12-AcquireFrame.hpp>
#include <DirectX12/DirectX12-RenderTargets.hpp>
#include <DirectX12/DirectX12-RenderPassDescriptor.hpp>
#include <DirectX12/DirectX12-Texture.hpp>

namespace TiRHI::DirectX12
{
    class Device;
    class RHI;
    class Surface;

    class TITANIUM_API SwapChain : public BaseSwapChain<SwapChain, Device, RenderPassDescriptor, RenderTargets, Texture>
    {
    public:
        static constexpr TiRHI::RhiApi Api = RhiApi::DirectX12;

        SwapChain() = delete;
        ~SwapChain();
        RHI_MOVE_ONLY(SwapChain);
        SwapChain(Device& device);

        struct Private
        {
        };

        bool build(Surface& surface);

        AcquiredFrame acquireNextImage();

        bool recreateSwapChain(Surface& surface);

        const RenderTargets& getCurrentRenderTargets() const;

        RenderTargets& getCurrentRenderTargets();

        const Texture& getCurrentSwapChainTexture() const;

        Texture& getCurrentSwapChainTexture();

    private:
        friend Private;

        MComPtr<IDXGISwapChain3> m_swapchain;

        uint32_t m_swapchainFrameIndex = 0u;

        bool createSwapChain(Surface& surface);

        bool queryBuffer();

        bool createRenderTarget();
    };

} // namespace TiRHI::DirectX12

#endif // TITANIUM_DIRECTX12_SWAPCHAIN_H
