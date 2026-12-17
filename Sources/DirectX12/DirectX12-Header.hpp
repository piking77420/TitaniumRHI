#ifndef TITANIUM_DIRECTX12_HEADER_H
#define TITANIUM_DIRECTX12_HEADER_H

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <wrl.h>
#include <Windows.h>
#include <cstdint>

#include <d3d12.h>
#include <dxgidebug.h>
#include <dxgi1_6.h>
#include <dxgi1_4.h>

namespace TiRHI::DirectX12
{
    template<typename T>
    using MComPtr = Microsoft::WRL::ComPtr<T>;

    [[nodiscard]] constexpr uint32_t calcSubresource(uint32_t mipLevel, uint32_t arrayLayer, uint32_t planeSlice,
                                                     uint32_t mipLevelCount, uint32_t arrayLayerCount) noexcept
    {
        return mipLevel + arrayLayer * mipLevelCount + planeSlice * mipLevelCount * arrayLayerCount;
    }

} // namespace TiRHI::DirectX12

#endif // TITANIUM_DIRECTX12_HEADER_H
