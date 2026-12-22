#ifndef TITANIUM_VULKAN_RHI_H
#define TITANIUM_VULKAN_RHI_H

#include <Titanium/API.hpp>
#include <Titanium/RHITypes.hpp>
#include <Titanium/RHI-BaseRHI.hpp>

#include <Vulkan-Instance.hpp>
#include <Vulkan-Device.hpp>

namespace TiRHI::Vulkan
{
    class TITANIUM_API RHI : public TiRHI::BaseRHI<RHI>
    {
    public:
        static constexpr TiRHI::RhiApi Api = RhiApi::Vulkan;

        RHI(const RhiCreate& rhiCreate);
        ~RHI() = default;

        Device newDevice();

        Instance& getInstance()
        {
            return m_instance;
        }

        const Instance& getInstance() const
        {
            return m_instance;
        }

        vk::Instance getNativeInstance()
        {
            return m_instance.getInstance();
        }

        [[nodiscard]] RhiApi getApi() const
        {
            return RhiApi::Vulkan;
        }

    private:
        Instance m_instance;

        void enumerateAvailableAdatper();

        bool isPhysicalDeviceValid(vk::PhysicalDevice physicalDevice);

        std::vector<vk::PhysicalDevice> getValidPhysicalDevices();
    };
}

#endif // TITANIUM_VULKAN_RHI_H
