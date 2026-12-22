#ifndef TITANIUM_VULKAN_COMPUTE_PIPELINE_H
#define TITANIUM_VULKAN_COMPUTE_PIPELINE_H

#include <Titanium/API.hpp>
#include <Titanium/RHI-BasePipeline.hpp>
#include <Vulkan/Vulkan-Header.hpp>
#include <Vulkan/Vulkan-DescriptorSet.hpp>
#include <Titanium/Private/FrameTracked.hpp>

namespace TiRHI::Vulkan
{
    class Device;

    class TITANIUM_API ComputePipeline : public BaseComputePipeline<ComputePipeline, Device, DescriptorSet>,
                            public TiRHI::Private::FrameTracked<ComputePipeline>
    {
    public:
        static constexpr TiRHI::RhiApi Api = RhiApi::Vulkan;

        ComputePipeline() = delete;
        ~ComputePipeline();
        ComputePipeline(const ComputePipeline&) = delete;
        ComputePipeline& operator=(const ComputePipeline&) = delete;
        ComputePipeline(ComputePipeline&&) noexcept;
        ComputePipeline& operator=(ComputePipeline&&) noexcept;

        explicit ComputePipeline(Device& device)
            : BaseComputePipeline(device)
        {
        }

        struct Private
        {
            static vk::Pipeline getPipeline(const ComputePipeline& pipeline)
            {
                return pipeline.m_pipeline;
            }

            static vk::PipelineLayout getPipelineLayout(const ComputePipeline& pipeline)
            {
                return pipeline.m_pipelineLayout;
            }
        };

        bool buildImpl();

    private:
        friend Private;

        vk::PipelineLayout m_pipelineLayout;
        vk::Pipeline m_pipeline;

        void destroy();
    };

} // namespace TiRHI::Vulkan

#endif // TITANIUM_VULKAN_COMPUTE_PIPELINE_H
