#ifndef TITANIUM_DIRECTX12_SAMPLER_H
#define TITANIUM_DIRECTX12_SAMPLER_H

#include <Titanium/API.hpp>
#include <Titanium/RHITypes.hpp>
#include <Titanium/RHI-BaseSampler.hpp>
#include <Titanium/Private/FrameTracked.hpp>
#include <DirectX12/DirectX12-Header.hpp>
#include <Private/DescriptorAllocator.hpp>

namespace TiRHI::DirectX12
{
    class RHI;
    class Device;

    class TITANIUM_API Sampler : public BaseSampler<Sampler, Device>, public TiRHI::Private::FrameTracked<Sampler>
    {
    public:
        static constexpr TiRHI::RhiApi Api = RhiApi::DirectX12;

        Sampler() = delete;
        ~Sampler();
        Sampler(Sampler&& other) noexcept;
        Sampler& operator=(Sampler&& other) noexcept;
        explicit Sampler(Device& device);

        bool build();

        const std::optional<TiRHI::DirectX12::Private::DescriptorHandle>& getCpuHandle() const
        {
            return m_samplerCpuHandle;
        }

    private:
        std::optional<TiRHI::DirectX12::Private::DescriptorHandle> m_samplerCpuHandle;
    };

}

#endif // TITANIUM_DIRECTX12_SAMPLER_H
