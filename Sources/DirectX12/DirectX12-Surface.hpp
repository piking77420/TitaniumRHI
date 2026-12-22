#ifndef TITANIUM_DIRECTX12_SURFACE_H
#define TITANIUM_DIRECTX12_SURFACE_H

#include <Titanium/API.hpp>
#include <Titanium/RHITypes.hpp>
#include <Titanium/RHI-Surface.hpp>
#include <DirectX12/DirectX12-Header.hpp>

namespace TiRHI::DirectX12
{
    class RHI;
    class Device;

    class TITANIUM_API Surface : public BaseSurface<Surface, Device>
    {
    public:
        static constexpr TiRHI::RhiApi Api = RhiApi::DirectX12;

        Surface() = delete;
        ~Surface() = default;
        explicit Surface(Device& device);

        bool build(WindowHandle handle);

        HANDLE getWindowHandle() const
        {
            return m_windowHandle;
        }

    private:
        HANDLE m_windowHandle{nullptr};
    };

}

#endif // TITANIUM_DIRECTX12_SURFACE_H
