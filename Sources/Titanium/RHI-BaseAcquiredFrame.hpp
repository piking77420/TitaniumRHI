#ifndef TITANIUM_BASE_ACQUIRE_FRAME_H
#define TITANIUM_BASE_ACQUIRE_FRAME_H

#include <Titanium/API.hpp>
#include <Titanium/RHITypes.hpp>

namespace TiRHI
{
    class TITANIUM_API BaseAcquiredFrame
    {
    public:
        explicit BaseAcquiredFrame() = delete;
        ~BaseAcquiredFrame() = default;
        explicit BaseAcquiredFrame(bool success);

        bool getSucces() const
        {
            return m_success;
        }

        explicit operator bool() const
        {
            return getSucces();
        }

    private:
        bool m_success{false};
    };

} // TiRHI

#endif // TITANIUM_BASE_ACQUIRE_FRAME_H
