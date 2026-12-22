#ifndef TITANIUM_VULKAN_COMMAND_LIST_H
#define TITANIUM_VULKAN_COMMAND_LIST_H

#include <Titanium/API.hpp>
#include <optional>
#include <memory_resource>
#include <map>

#include <Vulkan/Vulkan-Header.hpp>
#include <Vulkan/Private/TimeStampManager.hpp>
#include <Titanium/RHI-BaseCommandList.hpp>
#include <Vulkan/Vulkan-RenderTargets.hpp>
#include <Vulkan/Vulkan-Texture.hpp>
#include <Vulkan/Vulkan-Buffer.hpp>

namespace TiRHI::Vulkan
{
    class RHI;
    class Device;
    class RenderPassDescriptor;
    class GraphicPipeline;
    class ComputePipeline;
    class DescriptorSet;
    class Sampler;
    class Texture;
    class Buffer;

    class TITANIUM_API CommandList : public BaseCommandList<CommandList, Device, Vulkan::RenderTargets, Vulkan::RenderPassDescriptor,
                                               Vulkan::GraphicPipeline, Vulkan::ComputePipeline, DescriptorSet, Texture,
                                               Buffer, TiRHI::Vulkan::Private::TimeStampManager>
    {
    public:
        static constexpr TiRHI::RhiApi Api = RhiApi::Vulkan;

        CommandList() = delete;
        ~CommandList();
        CommandList(const CommandList&) = delete;
        CommandList& operator=(const CommandList&) = delete;
        CommandList(CommandList&&) noexcept = default;
        CommandList& operator=(CommandList&& other) noexcept = default;

        explicit CommandList(Device& device);

        bool build();

        bool beginRecord();

        bool endRecord();

        void beginTimeStamp(std::string_view name);

        void endTimeStamp();

        void beginDebugLabel(std::string_view name, std::optional<std::span<const float, 4>> color = {});

        void endDebugLabel();

        bool beginRenderPass(const BeginRenderPass& beginRenderPass, RenderTargets& renderTargets);

        void endRenderPass();

        bool beginRendering(const BeginRendering& beginRendering, RenderTargets& renderTarget);

        void endRendering();

        void setViewPort(const Viewport& viewPort);

        void setScissors(const Rect2D& rect2d);

        // Explicit range
        void transitionResource(Texture& texture, ResourceState state,
                                const TextureSubresourceRange& textureSubresourceRange);
        // whole texture at best
        void transitionResource(Texture& texture, ResourceState state);

        void transitionResource(Buffer& buffer, ResourceState state);

        void bindPipeline(GraphicPipeline& graphicPipeline);

        void bindPipeline(ComputePipeline& computePipeline);

        void bindDescriptorSet(DescriptorSet& descriptorSet, uint32_t set);

        void bindVertexBuffer(uint32_t bindingIndex, uint64_t offset, Buffer& buffer);

        void bindIndexBuffer(Buffer& buffer, uint64_t offset, IndexType format);

        void draw(uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance);

        void drawIndirect(Buffer& buffer, uint64_t offset, uint32_t drawCount);

        void drawIndirectCount(Buffer& buffer, uint64_t offset, Buffer& countBuffer, uint64_t countOffset,
                               uint32_t maxDrawCount);

        void drawIndexed(uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex, int32_t vertexOffset,
                         uint32_t firstInstance);

        void drawIndexedIndirect(Buffer& buffer, uint64_t offset, uint32_t drawCount);

        void drawIndexedIndirectCount(Buffer& buffer, uint64_t offset, Buffer& countBuffer, uint64_t countOffset,
                                      uint32_t maxDrawCount);

        void dispatchImpl(uint32_t x, uint32_t y, uint32_t z);

        void pushConstant(void* data, uint32_t size);

        void upload2d(Texture& texture, std::span<const std::byte> data);

        void generateMipmaps(Texture& texture, ResourceState stateAfterOp);

        void uploadBuffer(Buffer& buffer, uint64_t offset, std::span<const std::byte> data);

        vk::CommandBuffer getcurrentFrameCmb() const;

        void markResourceFrame(uint64_t submisionValue);

    private:
        std::vector<vk::UniqueCommandBuffer> m_commandBuffer;

        using TrackedResource =
            std::variant<Texture*, Sampler*, Buffer*, RenderTargets*, GraphicPipeline*, ComputePipeline*,
                         std::pair<DescriptorSet*, uint32_t>, Private::StagingBuffer>;
        std::vector<TrackedResource> m_trackedResources;

        struct VulkanStorage
        {
            std::vector<vk::ClearValue> clearValues;
            std::vector<vk::RenderingAttachmentInfoKHR> renderingInfo;
        } m_vulkanStorage;

        std::array<uint64_t, MaxFramesInFlight> m_lastSubmitedFrames;

        void trackResource(Texture& texture);

        void trackResource(Sampler& sampler);

        void trackResource(Buffer& buffer);

        void trackResource(GraphicPipeline& graphicPipeline);

        void trackResource(ComputePipeline& computePipeline);

        void trackResource(RenderTargets& renderTargets);

        void trackResource(DescriptorSet& descriptorSet);

        void trackResource(Private::StagingBuffer&& stagingBuffer);

        void trackResource(Private::StagingBuffer& stagingBuffer) = delete;

        void trackResource(const Private::StagingBuffer& stagingBuffer) = delete;
    };

} // namespace TiRHI::Vulkan

#endif // TITANIUM_VULKAN_COMMAND_LIST_H
