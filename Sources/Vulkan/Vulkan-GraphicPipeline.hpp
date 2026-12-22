#ifndef TITANIUM_VULKAN_GRAPHIC_PIPELINE_H
#define TITANIUM_VULKAN_GRAPHIC_PIPELINE_H

#include <Titanium/API.hpp>
#include <Titanium/RHI-BasePipeline.hpp>
#include <Vulkan/Vulkan-Header.hpp>
#include <Vulkan/Vulkan-DescriptorSet.hpp>
#include <Titanium/Private/FrameTracked.hpp>

namespace TiRHI::Vulkan
{
    class RHI;
    class Device;
    class RenderPassDescriptor;
    class RenderTargets;

    class TITANIUM_API GraphicPipeline
        : public BaseGraphicPipeline<GraphicPipeline, Device, DescriptorSet, RenderPassDescriptor, RenderTargets>,
                            public TiRHI::Private::FrameTracked<GraphicPipeline>
    {
    public:
        static constexpr TiRHI::RhiApi Api = RhiApi::Vulkan;

        GraphicPipeline() = delete;
        ~GraphicPipeline();
        GraphicPipeline(const GraphicPipeline&) = delete;
        GraphicPipeline& operator=(const GraphicPipeline&) = delete;
        GraphicPipeline(GraphicPipeline&&) noexcept;
        GraphicPipeline& operator=(GraphicPipeline&&) noexcept;

        GraphicPipeline(Device& device)
            : BaseGraphicPipeline(device)
        {
        }

        struct Private
        {
            static vk::Pipeline getPipeline(const GraphicPipeline& pipeline)
            {
                return pipeline.m_pipeline;
            }

            static vk::PipelineLayout getPipelineLayout(const GraphicPipeline& pipeline)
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

#endif // TITANIUM_VULKAN_GRAPHIC_PIPELINE_H
