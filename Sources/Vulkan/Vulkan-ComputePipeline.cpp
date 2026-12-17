#include <Vulkan/Vulkan-ComputePipeline.hpp>

#include <cstring>
#include <stdexcept>
#include <vector>

#include <Vulkan/Vulkan-Device.hpp>
#include <Vulkan/Private/RHIToVulkan.hpp>

namespace TiRHI::Vulkan
{
    ComputePipeline::~ComputePipeline()
    {
        destroy();
    }

    ComputePipeline::ComputePipeline(ComputePipeline&& other) noexcept
        : BaseComputePipeline(std::move(other))
    {
        m_pipelineLayout = std::exchange(other.m_pipelineLayout, vk::PipelineLayout{});
        m_pipeline = std::exchange(other.m_pipeline, vk::Pipeline{});
    }

    ComputePipeline& ComputePipeline::operator=(ComputePipeline&& other) noexcept
    {
        if (this == &other)
            return *this;

        destroy();
        BaseComputePipeline::operator=(std::move(other));
        m_pipelineLayout = std::exchange(other.m_pipelineLayout, vk::PipelineLayout{});
        m_pipeline = std::exchange(other.m_pipeline, vk::Pipeline{});
        return *this;
    }

    bool ComputePipeline::build()
    {
        const BinaryModule* computeBinary = nullptr;
        if (!getModule(&computeBinary, ShaderStage::Compute))
            return false;

        if (computeBinary->size == 0 || computeBinary->size % sizeof(uint32_t) != 0)
            throw std::runtime_error("Invalid SPIR-V size");

        std::vector<uint32_t> code(computeBinary->size / sizeof(uint32_t));
        std::memcpy(code.data(), computeBinary->data.get(), computeBinary->size);

        vk::ShaderModuleCreateInfo shaderModuleInfo{};
        shaderModuleInfo.setCode(code);
        vk::UniqueShaderModule computeModule = getDevice().getNativeDevice().createShaderModuleUnique(shaderModuleInfo);

        vk::PipelineShaderStageCreateInfo computeStage{};
        computeStage.setStage(vk::ShaderStageFlagBits::eCompute)
            .setModule(*computeModule)
            .setPName(computeBinary->entryPoint.data());

        std::vector<vk::DescriptorSetLayout> descriptorSetLayouts;
        const auto descriptorSetLayoutEntries = getDescriptorSetLayoutEntries();
        if (!descriptorSetLayoutEntries.empty())
        {
            descriptorSetLayouts.resize(getMaxSetIndex() + 1, VK_NULL_HANDLE);
            for (const auto& entry : descriptorSetLayoutEntries)
            {
                const vk::DescriptorSetLayout descriptorSetLayout =
                    Device::Private::getDescriptorManager(getDevice(), entry.type)
                        .getOrCreateDescriptorSetLayout(getDevice().getNativeDevice(), entry.layout);
                if (descriptorSetLayout == VK_NULL_HANDLE)
                {
                    RHI_LOG_ERROR(L"Failed to resolve descriptorSetLayout from pipeline", Api);
                    return false;
                }

                descriptorSetLayouts[entry.setIndex] = descriptorSetLayout;
            }
        }

        vk::PipelineLayoutCreateInfo layoutInfo{};
        layoutInfo.setSetLayouts(descriptorSetLayouts);

        if (const std::optional<PushConstant>& pushConstant = getPushConstant())
        {
            vk::PushConstantRange pushConstantRange{};
            pushConstantRange.setStageFlags(Vulkan::Private::toVulkan(pushConstant->flag))
                .setOffset(0)
                .setSize(pushConstant->size);
            layoutInfo.setPushConstantRanges(pushConstantRange);
        }

        // TODO hash layout too
        m_pipelineLayout = getDevice().getNativeDevice().createPipelineLayout(layoutInfo);

        vk::ComputePipelineCreateInfo pipelineInfo{};
        pipelineInfo.setStage(computeStage).setLayout(m_pipelineLayout);
        m_pipeline = getDevice().getNativeDevice().createComputePipeline(nullptr, pipelineInfo).value;

        if (m_pipeline == VK_NULL_HANDLE || m_pipelineLayout == VK_NULL_HANDLE)
        {
            // shoudl be called by the parent
            RHI_LOG_ERROR(std::format(L"Failed to buid compute pipeline {}", getNameW()), Api);
            return false;
        }

        vk::DebugUtilsObjectNameInfoEXT nameInfo{};
        nameInfo.objectType = vk::ObjectType::ePipeline;
        nameInfo.objectHandle = reinterpret_cast<uint64_t>(static_cast<VkPipeline>(m_pipeline));
        nameInfo.pObjectName = getName().data();
        getDevice().getNativeDevice().setDebugUtilsObjectNameEXT(nameInfo);

        return m_pipeline != VK_NULL_HANDLE;
    }

    void ComputePipeline::destroy()
    {
        Device::Private::getDeferredDeletionQueue(getDevice())
            .retire(getLastFrameUsed(),
                    [device = getDevice().getNativeDevice(),
                     pipelineLayout = std::exchange(m_pipelineLayout, vk::PipelineLayout{}),
                     pipeline = std::exchange(m_pipeline, vk::Pipeline{})]()
                    {
                        device.destroyPipeline(pipeline);
                        device.destroyPipelineLayout(pipelineLayout);
                    });
    }

} // namespace TiRHI::Vulkan
