#ifndef TITANIUM_DIRECTX12_RENDER_TARGETS_H
#define TITANIUM_DIRECTX12_RENDER_TARGETS_H

#include <Titanium/API.hpp>
#include <Titanium/RHI-SpecialMembers.hpp>
#include <span>
#include <vector>
#include <Titanium/RHI-BaseRenderTargets.hpp>
#include <DirectX12/DirectX12-Header.hpp>
#include <DirectX12/DirectX12-RenderPassDescriptor.hpp>

namespace TiRHI::DirectX12
{
    class RHI;
    class Device;
    class Texture;

    class TITANIUM_API RenderTargets : public BaseRenderTargets<RenderTargets, Device, RenderPassDescriptor, Texture>
    {
    public:
        static constexpr TiRHI::RhiApi Api = RhiApi::DirectX12;

        RenderTargets() = delete;
        ~RenderTargets() = default;
        RHI_MOVE_ONLY(RenderTargets);
        RenderTargets(Device& device);

        struct Private
        {
        };

        bool build();

    private:
        friend Private;
    };

} // namespace TiRHI::DirectX12

#endif // TITANIUM_DIRECTX12_RENDER_TARGETS_H
