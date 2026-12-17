#include <Vulkan/Vulkan-RHI.hpp>

#include <Titanium/Log.hpp>

namespace TiRHI::Vulkan
{
    [[nodiscard]] bool supportExtension(const std::vector<vk::ExtensionProperties>& extensions,
                                        const char* extensionName)
    {
        for (const auto& extension : extensions)
        {
            if (std::strcmp(extension.extensionName.data(), extensionName) == 0)
                return true;
        }

        return false;
    }

    std::vector<AdapterFeatures>
    getAdapterFeatures(const std::vector<vk::ExtensionProperties>& extensions,
                       const vk::PhysicalDeviceDescriptorIndexingFeatures& physicalDeviceDescriptorIndexingFeatures,
                       const vk::PhysicalDeviceVulkan11Features& features11)
    {
        std::vector<AdapterFeatures> result;

        if (features11.shaderDrawParameters && supportExtension(extensions, VK_KHR_DRAW_INDIRECT_COUNT_EXTENSION_NAME))
        {
            result.push_back(AdapterFeatures::DrawIndirect);
        }

        if (supportExtension(extensions, VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME))
        {
            result.push_back(AdapterFeatures::DynamicRendering);
        }

        const bool accelerationStructure = supportExtension(extensions, VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME);

        if (accelerationStructure && supportExtension(extensions, VK_KHR_RAY_QUERY_EXTENSION_NAME))
        {
            result.push_back(AdapterFeatures::RayQuery);
        }

        if (physicalDeviceDescriptorIndexingFeatures.shaderSampledImageArrayNonUniformIndexing &&
            physicalDeviceDescriptorIndexingFeatures.descriptorBindingSampledImageUpdateAfterBind &&
            physicalDeviceDescriptorIndexingFeatures.shaderUniformBufferArrayNonUniformIndexing &&
            physicalDeviceDescriptorIndexingFeatures.descriptorBindingUniformBufferUpdateAfterBind &&
            physicalDeviceDescriptorIndexingFeatures.shaderStorageBufferArrayNonUniformIndexing &&
            physicalDeviceDescriptorIndexingFeatures.descriptorBindingStorageBufferUpdateAfterBind)
        {
            result.push_back(AdapterFeatures::BindlessSet);
        }

        if (accelerationStructure && supportExtension(extensions, VK_KHR_RAY_TRACING_PIPELINE_EXTENSION_NAME))
        {
            result.push_back(AdapterFeatures::RayTracingPipeline);
        }

        if (supportExtension(extensions, VK_EXT_MESH_SHADER_EXTENSION_NAME))
        {
            result.push_back(AdapterFeatures::MeshShader);
        }

        return result;
    }

    Adapter::Properties::Limits getDevicePropertiesLimits(vk::PhysicalDeviceProperties properties)
    {
        Adapter::Properties::Limits limits;
        limits.minUniformBufferOffset = properties.limits.minUniformBufferOffsetAlignment;
        limits.maxAnisotropy = properties.limits.maxSamplerAnisotropy;
        limits.timeStampPeriod = properties.limits.timestampPeriod;
        return limits;
    }

    Adapter::Properties::MemoryLimits
    getDevicePropertiesMemoryLimits(const vk::PhysicalDeviceMemoryProperties& memoryProperties)
    {
        Adapter::Properties::MemoryLimits limits{};
        limits.vramMemoryBytes = 0;
        for (size_t i = 0; i < static_cast<size_t>(memoryProperties.memoryHeapCount); i++)
        {
            const auto& heap = memoryProperties.memoryHeaps[i];

            if (heap.flags & vk::MemoryHeapFlagBits::eDeviceLocal)
                limits.vramMemoryBytes += heap.size;
        }

        return limits;
    }

    Adapter::Properties getDeviceProperty(vk::PhysicalDevice physicalDevice)
    {
        Adapter::Properties rhiProperty{};

        const vk::PhysicalDeviceProperties& vkPhysicalDeviceProperties = physicalDevice.getProperties();
        rhiProperty.limits = getDevicePropertiesLimits(vkPhysicalDeviceProperties);
        rhiProperty.deviceType = [&vkPhysicalDeviceProperties]()
        {
            switch (vkPhysicalDeviceProperties.deviceType)
            {
            case vk::PhysicalDeviceType::eDiscreteGpu:
                return Adapter::Properties::Type::DiscreteGpu;

            case vk::PhysicalDeviceType::eIntegratedGpu:
                return Adapter::Properties::Type::IntegratedGpu;

            case vk::PhysicalDeviceType::eVirtualGpu:
                return Adapter::Properties::Type::VirtualGpu;

            case vk::PhysicalDeviceType::eCpu:
                return Adapter::Properties::Type::Cpu;

            case vk::PhysicalDeviceType::eOther:
            default:
                return Adapter::Properties::Type::Unknow;
            }
        }();
        rhiProperty.memoryLimits = getDevicePropertiesMemoryLimits(physicalDevice.getMemoryProperties());

        return rhiProperty;
    }

    RHI::RHI(const TiRHI::RhiCreate& create)
        : TiRHI::BaseRHI<Vulkan::RHI>(create)
        , m_instance(*this)
    {
        enumerateAvailableAdatper();
    }

    Device RHI::newDevice()
    {
        return Device(*this);
    }

    std::vector<vk::PhysicalDevice> RHI::getValidPhysicalDevices()
    {
        std::vector<vk::PhysicalDevice> physicalDevices = m_instance.getInstance().enumeratePhysicalDevices();
        for (auto it = physicalDevices.begin(); it != physicalDevices.end();)
        {
            if (!isPhysicalDeviceValid(*it))
                it = physicalDevices.erase(it);
            else
                ++it;
        }

        return physicalDevices;
    }

    void RHI::enumerateAvailableAdatper()
    {
        m_adapters.clear();

        std::vector<vk::PhysicalDevice> physicalDevices = getValidPhysicalDevices();
        m_adapters.reserve(physicalDevices.size());

        for (size_t i = 0; i < physicalDevices.size(); i++)
        {
            const vk::PhysicalDevice& physicalDevice = physicalDevices[i];
            const std::vector<vk::ExtensionProperties> deviceExtensionProperties =
                physicalDevice.enumerateDeviceExtensionProperties();

            const auto features =
                physicalDevice.getFeatures2<vk::PhysicalDeviceFeatures2, vk::PhysicalDeviceDescriptorIndexingFeatures,
                                            vk::PhysicalDeviceVulkan11Features>();
            const auto& descriptorIndexingFeatures = features.get<vk::PhysicalDeviceDescriptorIndexingFeatures>();
            const auto& features11 = features.get<vk::PhysicalDeviceVulkan11Features>();

            const vk::PhysicalDeviceProperties properties = physicalDevice.getProperties();
            const std::string_view name{properties.deviceName.data()};
            const std::wstring wideName(name.begin(), name.end());

            RHI_LOG_VERBOSE(std::format(L"GPU: {}", wideName), RhiApi::Vulkan);
            m_adapters.emplace_back(Adapter(name,
                                            getAdapterFeatures(deviceExtensionProperties, descriptorIndexingFeatures,
                                                               features11),
                                            getDeviceProperty(physicalDevice), properties.vendorID));
        }

        assert(physicalDevices.size() == m_adapters.size());
        if (physicalDevices.size() != m_adapters.size())
        {
            RHI_LOG_ERROR(L"Something went wrong when enumerate adapter", RhiApi::Vulkan);
        }
    }

    bool RHI::isPhysicalDeviceValid(vk::PhysicalDevice device)
    {
        const auto extensions = device.enumerateDeviceExtensionProperties();

        if (!supportExtension(extensions, VK_KHR_SWAPCHAIN_EXTENSION_NAME))
            return false;

        const auto properties = device.getProperties();

        if (properties.apiVersion < VK_API_VERSION_1_2)
            return false;

        vk::PhysicalDeviceTimelineSemaphoreFeatures timelineFeatures{};

        vk::PhysicalDeviceFeatures2 features{};
        features.setPNext(&timelineFeatures);

        device.getFeatures2(&features);

        if (!timelineFeatures.timelineSemaphore)
            return false;

        return true;
    }

} // namespace TiRHI::Vulkan
