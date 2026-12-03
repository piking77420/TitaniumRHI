#include <variant>

#include <Vulkan/Vulkan-CommandList.hpp>
#include <Titanium/Log.hpp>
#include <Vulkan/Vulkan-Device.hpp>
#include <Vulkan/Vulkan-RHI.hpp>
#include <Vulkan/Vulkan-Device.hpp>
#include <Vulkan/Vulkan-ComputePipeline.hpp>
#include <Vulkan/Vulkan-GraphicPipeline.hpp>
#include <Vulkan/Vulkan-Sampler.hpp>
#include <Vulkan/Vulkan-DescriptorSet.hpp>
#include <Vulkan/Private/Transition.hpp>
#include <Vulkan/Private/RHIToVulkan.hpp>
#include <Vulkan/Private/StaginBuffer.hpp>
#include <Vulkan/Vulkan-CommandList.hpp>
#include <Vulkan/Private/MipMap.hpp>

namespace TiRHI::Vulkan
{
    [[nodiscard]]
    constexpr bool isValidBufferState(ResourceState state) noexcept
    {
        switch (state)
        {
        case ResourceState::RenderTarget:
        case ResourceState::DepthWrite:
        case ResourceState::DepthRead:
        case ResourceState::Present:
        case ResourceState::Count:
            return false;

        default:
            return true;
        }
    }

    CommandList::CommandList(Device& device)
        : BaseCommandList(device)
    {
    }

    CommandList::~CommandList()
    {
        auto& defferedDeleteQueue = Device::Private::getDeferredDeletionQueue(getDevice());
        for (size_t i = 0; i < m_commandBuffer.size(); i++)
        {
            defferedDeleteQueue.retire(m_lastSubmitedFrames[i], [cmdBuffer = std::move(m_commandBuffer[i])]() {});
        }
    }

    bool CommandList::build()
    {
        vk::CommandPool commandPool = Device::Private::getDefaultCommandPool(getDevice());

        if (commandPool == VK_NULL_HANDLE) [[unlikely]]
        {
            RHI_LOG_ERROR(L"Failed to create command pool", RhiApi::Vulkan);
            return false;
        }

        vk::CommandBufferAllocateInfo vkCommandBufferAllocateInfo{};
        vkCommandBufferAllocateInfo.sType = vk::StructureType::eCommandBufferAllocateInfo;
        vkCommandBufferAllocateInfo.commandPool = commandPool;
        vkCommandBufferAllocateInfo.level = vk::CommandBufferLevel::ePrimary;
        vkCommandBufferAllocateInfo.commandBufferCount = getRHI().getFrameInFlight();

        m_commandBuffer = getDevice().getNativeDevice().allocateCommandBuffersUnique(vkCommandBufferAllocateInfo);
        if (m_commandBuffer.empty())
        {
            RHI_LOG_ERROR(L"Failed to allocate command buffers", RhiApi::Vulkan);
            return false;
        }

        return true;
    }

    bool CommandList::beginRecord()
    {
        if (!onBeginRecord())
            return false;

        vk::CommandBufferBeginInfo beginInfo{};
        beginInfo.flags = {};
        getcurrentFrameCmb().reset();
        getcurrentFrameCmb().begin(beginInfo);
        m_trackedResources.clear();

        return true;
    }

    bool CommandList::endRecord()
    {
        getcurrentFrameCmb().end();
        onEndRecord();
        return true;
    }

    void CommandList::beginDebugLabel(std::string_view name, std::optional<std::span<const float, 4>> color)
    {
        if (!getRHI().getUseDebugLabel())
            return;

        vk::DebugUtilsLabelEXT label{};
        label.pLabelName = name.data();

        if (color)
        {
            std::copy(color->begin(), color->end(), label.color.begin());
        }

        getcurrentFrameCmb().beginDebugUtilsLabelEXT(label);
    }

    void CommandList::endDebugLabel()
    {
        if (!getRHI().getUseDebugLabel())
            return;

        getcurrentFrameCmb().endDebugUtilsLabelEXT();
    }

    void CommandList::beginTimeStamp(std::string_view name)
    {
        Device::Private::getTimeStampManager(getDevice())
            .onNewTimeStamp(getcurrentFrameCmb(), name, getRHI().getCurrentFrame());
    }

    void CommandList::endTimeStamp()
    {
        Device::Private::getTimeStampManager(getDevice())
            .onEndTimeStamp(getcurrentFrameCmb(), getRHI().getCurrentFrame());
    }

    bool CommandList::beginRenderPass(const BeginRenderPass& beginRenderPass, RenderTargets& renderTargets)
    {
        if (!onBeginRenderPass(beginRenderPass, renderTargets))
            return false;

        const auto* pass = renderTargets.getRenderPassDescriptor();
        if (!pass)
            return false;

        const auto colorAttachments = pass->getColorAttachements();
        const auto depthAttachment = pass->getDepthAttachement();

        const size_t attachmentCount = colorAttachments.size() + (depthAttachment.has_value() ? 1 : 0);

        // Validate before beginning the render pass.
        if (beginRenderPass.clearColors.size() > colorAttachments.size())
            return false;

        // Assuming all color attachments use LoadOp::Clear.
        if (beginRenderPass.clearColors.size() < colorAttachments.size())
            return false;

        if (depthAttachment && depthAttachment->loadOp == LoadOp::Clear && !beginRenderPass.clearDepthStencil)
            return false;

        m_vulkanStorage.clearValues.clear();
        m_vulkanStorage.clearValues.reserve(attachmentCount);

        // Color attachments
        for (size_t i = 0; i < beginRenderPass.clearColors.size(); ++i)
        {
            m_vulkanStorage.clearValues.emplace_back().setColor(
                vk::ClearColorValue{beginRenderPass.clearColors[i].color});
        }

        // Depth/stencil attachment is the last attachment.
        if (depthAttachment && beginRenderPass.clearDepthStencil)
        {
            const auto& ds = *beginRenderPass.clearDepthStencil;

            m_vulkanStorage.clearValues.emplace_back().setDepthStencil(
                vk::ClearDepthStencilValue{ds.depth, ds.stencil});
        }

        const vk::Rect2D renderArea = Vulkan::Private::toVulkan(beginRenderPass.renderArea);

        vk::RenderPassBeginInfo beginInfo{};
        beginInfo.setRenderPass(pass->getNativeRenderPass())
            .setFramebuffer(RenderTargets::Private::getFrameBuffer(renderTargets))
            .setRenderArea(renderArea)
            .setClearValues(m_vulkanStorage.clearValues);

        getcurrentFrameCmb().beginRenderPass(beginInfo, vk::SubpassContents::eInline);
        trackResource(renderTargets);
        return true;
    }

    void CommandList::endRenderPass()
    {
        getcurrentFrameCmb().endRenderPass();
        onEndRenderPass();
    }

    bool CommandList::beginRendering(const BeginRendering& beginRendering, RenderTargets& renderTarget)
    {
        if (!onBeginRendering(beginRendering, renderTarget))
            return false;

        const std::span colorAttachments = renderTarget.getColorAttachements();
        const std::optional depthAttachment = renderTarget.getDepthAttachement();

        std::vector<vk::RenderingAttachmentInfoKHR>& renderingInfoAttachement = m_vulkanStorage.renderingInfo;
        renderingInfoAttachement.clear();
        const size_t colorAttachementCount = colorAttachments.size();
        const bool hasDepth = depthAttachment.operator bool();
        renderingInfoAttachement.reserve(colorAttachementCount + (hasDepth ? 1 : 0));

        for (size_t i = 0; i < colorAttachementCount; i++)
        {
            vk::RenderingAttachmentInfoKHR& info = renderingInfoAttachement.emplace_back();
            info.imageView = Texture::Private::getImageView(*colorAttachments[i]);
            info.imageLayout = vk::ImageLayout::eColorAttachmentOptimal;
            info.loadOp = Vulkan::Private::toVulkanAttachementLoadOp(beginRendering.colorTargets[i].loadOp);
            info.storeOp = Vulkan::Private::toVulkanAttachementStoreOp(beginRendering.colorTargets[i].storeOp);
            info.clearValue.color = vk::ClearColorValue(beginRendering.colorTargets[i].clearColor.color);
        }

        if (hasDepth)
        {
            vk::RenderingAttachmentInfoKHR& info = renderingInfoAttachement.emplace_back();
            info.imageView = Texture::Private::getImageView(**depthAttachment);
            info.imageLayout = vk::ImageLayout::eDepthStencilAttachmentOptimal;
            info.loadOp = Vulkan::Private::toVulkanAttachementLoadOp(beginRendering.depthTarget->loadOp);
            info.storeOp = Vulkan::Private::toVulkanAttachementStoreOp(beginRendering.depthTarget->storeOp);
            info.clearValue.depthStencil =
                vk::ClearDepthStencilValue{beginRendering.depthTarget->clearDepthStencil.depth,
                                           beginRendering.depthTarget->clearDepthStencil.stencil};
        }

        vk::RenderingInfoKHR renderingInfo{};
        renderingInfo.renderArea = Vulkan::Private::toVulkan(beginRendering.renderArea);
        renderingInfo.layerCount = 1;
        renderingInfo.colorAttachmentCount = static_cast<uint32_t>(colorAttachementCount);
        renderingInfo.pColorAttachments = renderingInfoAttachement.data();

        if (hasDepth)
            renderingInfo.pDepthAttachment = &renderingInfoAttachement.back();

        getcurrentFrameCmb().beginRenderingKHR(renderingInfo);

        return true;
    }

    void CommandList::endRendering()
    {
        onEndRendering();
        getcurrentFrameCmb().endRendering();
    }

    void CommandList::setViewPort(const Viewport& viewPort)
    {
        const vk::Viewport viewport{viewPort.position.x,    viewPort.position.y, viewPort.extend.width,
                                    viewPort.extend.height, viewPort.minDepth,   viewPort.maxDepth};
        getcurrentFrameCmb().setViewport(0, viewport);
    }

    void CommandList::setScissors(const Rect2D& rect2d)
    {
        const vk::Rect2D scissor{{rect2d.offset.x, rect2d.offset.y}, {rect2d.extend.width, rect2d.extend.height}};

        getcurrentFrameCmb().setScissor(0, scissor);
    }
    // TODO refactor
    void CommandList::transitionResource(Texture& texture, const ResourceState state,
                                         TextureSubresourceRange textureSubresourceRange)
    {
        const ResourceState currentState = texture.getState();
        if (state != ResourceState::Undefined && Vulkan::Private::requiresBarrier(currentState, state))
        {
            if (Texture::Private::getImage(texture) == VK_NULL_HANDLE) [[unlikely]]
                return;

            assert(state != ResourceState::CopyDestination ||
                   (texture.getFlags() & TextureFlags::CopyDestination) != TextureFlags::None);

            using namespace Private;

            const TransitionData& transitionData = transitionMap[getResourceCombinaisonIndex(currentState, state)];

            const vk::ImageMemoryBarrier barrier =
                makeImageBarrier(texture, currentState, state, textureSubresourceRange);

            getcurrentFrameCmb().pipelineBarrier(transitionData.srcPipelineStageFlag,
                                                 transitionData.dstPipelineStageFlag, transitionData.dependencyFlags,
                                                 {}, {}, barrier);
        }
        texture.setState(state);
        trackResource(texture);
    }

    void CommandList::transitionResource(Buffer& buffer, ResourceState state)
    {
        if (buffer.getVkBufferFrame() == VK_NULL_HANDLE) [[unlikely]]
        {
            RHI_LOG_ERROR(L"Cannot transition buffer: the Vulkan buffer handle is null.", Api);
            return;
        }

        const ResourceState currentState = buffer.getState();
        if (state != ResourceState::Undefined && Vulkan::Private::requiresBarrier(currentState, state))
        {

            if (!isValidBufferState(state))
            {
                RHI_LOG_ERROR(std::format(L"Cannot transition buffer from '{}' to '{}': "
                                          L"the requested resource state is invalid for buffers.",
                                          toWString(currentState), toWString(state)),
                              Api);
                return;
            }
            using namespace Private;
            const vk::BufferMemoryBarrier barrier = makeBufferBarrier(buffer, currentState, state);
            const TransitionData& transitionData = transitionMap[getResourceCombinaisonIndex(currentState, state)];

            getcurrentFrameCmb().pipelineBarrier(transitionData.srcPipelineStageFlag,
                                                 transitionData.dstPipelineStageFlag, {}, {}, barrier, {});
        }

        buffer.setState(state);
        trackResource(buffer);
    }

    void CommandList::bindPipeline(GraphicPipeline& graphicPipeline)
    {
        BaseCommandList::bindPipeline(graphicPipeline);
        getcurrentFrameCmb().bindPipeline(vk::PipelineBindPoint::eGraphics,
                                          GraphicPipeline::Private::getPipeline(graphicPipeline));
        trackResource(graphicPipeline);
    }

    void CommandList::bindPipeline(ComputePipeline& computePipeline)
    {
        BaseCommandList::bindPipeline(computePipeline);
        getcurrentFrameCmb().bindPipeline(vk::PipelineBindPoint::eCompute,
                                          ComputePipeline::Private::getPipeline(computePipeline));
        trackResource(computePipeline);
    }

    void CommandList::bindDescriptorSet(DescriptorSet& descriptorSet, uint32_t set)
    {
        if (std::holds_alternative<std::monostate>(m_recordState.pipeline)) [[unlikely]]
            return;

        std::array<vk::DescriptorSet, 1> vkDescriporSet = {
            DescriptorSet::Private::getDescriptorSetFrame(descriptorSet)};
        std::visit(overloads{[](std::monostate) { ; },
                             [&](const GraphicPipeline* pipeline)
                             {
                                 if (!pipeline)
                                     return;

                                 getcurrentFrameCmb().bindDescriptorSets(
                                     vk::PipelineBindPoint::eGraphics,
                                     GraphicPipeline::Private::getPipelineLayout(*pipeline), set, vkDescriporSet, {});
                             },
                             [&](const ComputePipeline* pipeline)
                             {
                                 if (!pipeline)
                                     return;
                                 getcurrentFrameCmb().bindDescriptorSets(
                                     vk::PipelineBindPoint::eCompute,
                                     ComputePipeline::Private::getPipelineLayout(*pipeline), set, vkDescriporSet, {});
                             }},
                   m_recordState.pipeline);

        for (auto& binding : descriptorSet.getBindingsLayout().bindings)
        {
            std::visit(
                [&](auto&& value)
                {
                    using T = std::remove_cvref_t<decltype(value)>;

                    if constexpr (std::is_same_v<T, DescriptorSet::SampledTexture>)
                    {
                        if (value.texture)
                            m_trackedResources.emplace_back(value.texture);

                        if (value.sampler)
                            m_trackedResources.emplace_back(value.sampler);
                    }
                    else if constexpr (std::is_same_v<T, DescriptorSet::UnorderedAccessTexture>)
                    {
                        if (value.texture)
                            m_trackedResources.emplace_back(value.texture);
                    }
                    else if constexpr (std::is_same_v<T, DescriptorSet::ConstantBuffer> ||
                                       std::is_same_v<T, DescriptorSet::ReadOnlyBuffer> ||
                                       std::is_same_v<T, DescriptorSet::UnorderedAccessBuffer>)
                    {
                        if (value.buffer)
                        {
                            m_trackedResources.emplace_back(std::in_place_type<std::pair<Buffer*, uint32_t>>,
                                                            value.buffer, value.buffer->getFrameAllocationIndex());
                        }
                    }
                    else
                    {
                        static_assert(AlwaysFalse<T>, "Unsupported descriptor binding type");
                    }
                },
                binding);
        }
        trackResource(descriptorSet);
    }

    void CommandList::bindVertexBuffer(uint32_t bindingIndex, uint64_t offset, Buffer& buffer)
    {
        if (!buffer) [[unlikely]]
            return;

        if (!onBindBuffer()) [[unlikely]]
            return;

        getcurrentFrameCmb().bindVertexBuffers(bindingIndex, buffer.getVkBufferFrame(), offset);
        trackResource(buffer);
    }

    void CommandList::bindIndexBuffer(Buffer& buffer, uint64_t offset, IndexType format)
    {
        if (!buffer) [[unlikely]]
            return;

        if (!onBindBuffer()) [[unlikely]]
        {
            return;
        }

        getcurrentFrameCmb().bindIndexBuffer(buffer.getVkBufferFrame(), static_cast<vk::DeviceSize>(offset),
                                             Vulkan::Private::toVulkan(format));
        trackResource(buffer);
    }

    void CommandList::draw(uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance)
    {
        getDevice().getVolkTable().vkCmdDraw(getcurrentFrameCmb(), vertexCount, instanceCount, firstVertex,
                                             firstInstance);
    }

    void CommandList::drawIndirect(Buffer& buffer, uint64_t offset, uint32_t drawCount)
    {
        assert(buffer.getState() == ResourceState::IndirectArgument);
        assert((buffer.getUsage() & TiRHI::BufferUsage::Indirect) != TiRHI::BufferUsage::None);

        if (!buffer) [[unlikely]]
            return;

        getDevice().getVolkTable().vkCmdDrawIndirect(getcurrentFrameCmb(), buffer.getVkBufferFrame(),
                                                     static_cast<vk::DeviceSize>(offset), drawCount,
                                                     sizeof(DrawIndirectCommand));
        trackResource(buffer);
    }

    void CommandList::drawIndexed(uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex,
                                  int32_t vertexOffset, uint32_t firstInstance)
    {
        getcurrentFrameCmb().drawIndexed(indexCount, instanceCount, firstIndex, vertexOffset, firstInstance);
    }

    void CommandList::drawIndexedIndirect(Buffer& buffer, uint64_t offset, uint32_t drawCount)
    {
        assert(buffer.getState() == ResourceState::IndirectArgument);
        assert((buffer.getUsage() & TiRHI::BufferUsage::Indirect) != TiRHI::BufferUsage::None);

        if (!buffer) [[unlikely]]
            return;

        getDevice().getVolkTable().vkCmdDrawIndexedIndirect(getcurrentFrameCmb(), buffer.getVkBufferFrame(),
                                                            static_cast<vk::DeviceSize>(offset), drawCount,
                                                            sizeof(DrawIndexedIndirectCommand));
        trackResource(buffer);
    }

    void CommandList::dispatchImpl(uint32_t x, uint32_t y, uint32_t z)
    {
        if (!std::holds_alternative<ComputePipeline*>(m_recordState.pipeline))
        {
            RHI_LOG_ERROR(
                std::format(L"Command list :{}, Missing bindinded compute pipline while dispatch", getNameW()), Api);
            return;
        }
        getDevice().getVolkTable().vkCmdDispatch(getcurrentFrameCmb(), x, y, z);
    }

    void CommandList::pushConstant(void* data, uint32_t size)
    {
        if (data == nullptr || size == 0)
            return;

        if (std::holds_alternative<std::monostate>(m_recordState.pipeline))
            return;

        struct PipelinePushConstantInfo
        {
            vk::PipelineLayout layout{};
            const std::optional<PushConstant>* pushConstant = nullptr;
        };

        const PipelinePushConstantInfo pipelineInfo = std::visit(
            overloads{[](std::monostate) { return PipelinePushConstantInfo{}; },
                      [](const GraphicPipeline* pipeline)
                      {
                          if (!pipeline)
                              return PipelinePushConstantInfo{};
                          return PipelinePushConstantInfo{GraphicPipeline::Private::getPipelineLayout(*pipeline),
                                                          &pipeline->getPushConstant()};
                      },
                      [](const ComputePipeline* pipeline)
                      {
                          if (!pipeline)
                              return PipelinePushConstantInfo{};
                          return PipelinePushConstantInfo{ComputePipeline::Private::getPipelineLayout(*pipeline),
                                                          &pipeline->getPushConstant()};
                      }},
            m_recordState.pipeline);

        if (pipelineInfo.layout == VK_NULL_HANDLE)
        {
            RHI_LOG_ERROR(L"vk::PipelineLayout was null", Api);
            return;
        }

        if (!pipelineInfo.pushConstant || !*pipelineInfo.pushConstant)
            return;

        const PushConstant& pushConstant = **pipelineInfo.pushConstant;
        assert(size == pushConstant.size);
        getcurrentFrameCmb().pushConstants(pipelineInfo.layout, Vulkan::Private::toVulkan(pushConstant.flag), 0u,
                                           pushConstant.size, data);
    }

    void CommandList::upload2d(Texture& texture, std::span<const std::byte> data)
    {
        if (!texture) [[unlikely]]
            return;

        assert(texture.getState() == ResourceState::CopyDestination);
        std::array<vk::BufferImageCopy, 1> bufferImageCopy{};
        bufferImageCopy[0]
            .setBufferOffset(0)
            .setBufferRowLength(0)
            .setBufferImageHeight(0)
            .setImageSubresource(vk::ImageSubresourceLayers{}
                                     .setAspectMask(vk::ImageAspectFlagBits::eColor)
                                     .setMipLevel(0)
                                     .setBaseArrayLayer(0)
                                     .setLayerCount(1))
            .setImageOffset({0, 0, 0})
            .setImageExtent({texture.getWidth(), texture.getHeight(), 1});

        const vk::Image vktexture = Texture::Private::getImage(texture);

        if (vktexture == VK_NULL_HANDLE) [[unlikely]]
            return;

        Vulkan::Private::StagingBuffer stagingBuffer(getDevice(), data.size_bytes(),
                                                     std::string(texture.getName()) + " Staging buffer");

        if (stagingBuffer.getBuffer() == VK_NULL_HANDLE) [[unlikely]]
            return;

        if (std::byte* ptr = stagingBuffer.mapData()) [[likely]]
        {
            std::memcpy(ptr, data.data(), data.size_bytes());
            stagingBuffer.unmapData();
        }

        getcurrentFrameCmb().copyBufferToImage(stagingBuffer.getBuffer(), vktexture,
                                               vk::ImageLayout::eTransferDstOptimal, bufferImageCopy);
        trackResource(std::move(stagingBuffer));
        trackResource(texture);
    }

    void CommandList::generateMipmaps(Texture& texture, ResourceState stateAfterOp)
    {
        assert(texture.getState() == ResourceState::CopySource);
        assert(texture.getState() != ResourceState::Undefined && texture.getState() != ResourceState::Count);
        assert((texture.getFlags() & TextureFlags::GenerateMipmaps) != TextureFlags::None);
        assert(texture.getLevel() != 0);

        if (texture.getLevel() == 0)
        {
            return;
        }

        using namespace Private;

        const TransitionData& transitionData =
            transitionMap[getResourceCombinaisonIndex(texture.getState(), stateAfterOp)];

        const vk::AccessFlags desiredAccesFlagAfterOp = transitionData.dstAccessMask;
        const vk::ImageLayout desciredImageLayoutAfterOp = Vulkan::Private::toVulkanImageLayout(stateAfterOp);

        Vulkan::Private::generateMipMap(texture, getDevice().getNativePhysicalDevice(), getcurrentFrameCmb(),
                                        desiredAccesFlagAfterOp, desciredImageLayoutAfterOp);

        texture.setState(stateAfterOp);
        trackResource(texture);
    }

    void CommandList::uploadBuffer(Buffer& buffer, uint64_t offset, std::span<const std::byte> data)
    {
        if (!buffer) [[unlikely]]
            return;

        if (data.empty())
            return;

        assert(buffer.getState() == ResourceState::CopyDestination);

        assert(offset <= buffer.getSize());
        assert(data.size_bytes() <= buffer.getSize() - offset);

        Vulkan::Private::StagingBuffer stagingBuffer(getDevice(), data.size_bytes(),
                                                     std::string(buffer.getName()) + " Staging buffer");

        if (stagingBuffer.getBuffer() == VK_NULL_HANDLE) [[unlikely]]
            return;

        std::byte* ptr = stagingBuffer.mapData();

        if (!ptr) [[unlikely]]
            return;

        std::memcpy(ptr, data.data(), data.size_bytes());
        stagingBuffer.unmapData();

        vk::BufferCopy region{};
        region.srcOffset = static_cast<vk::DeviceSize>(0);
        region.dstOffset = static_cast<vk::DeviceSize>(offset);
        region.size = data.size_bytes();

        getcurrentFrameCmb().copyBuffer(stagingBuffer.getBuffer(), buffer.getVkBufferFrame(), region);

        trackResource(buffer);
        trackResource(std::move(stagingBuffer));
    }

    vk::CommandBuffer CommandList::getcurrentFrameCmb() const
    {
        return m_commandBuffer[getRHI().getCurrentFrame()].get();
    }

    vk::ImageMemoryBarrier CommandList::makeImageBarrier(Texture& texture, ResourceState current, ResourceState target,
                                                         TextureSubresourceRange textureSubresourceRange)
    {
        using namespace Private;

        // TODO be able to choose level an layer
        vk::ImageSubresourceRange range{};
        range.aspectMask = imageAspectFlagBitsFromFormat(texture.getFormat());
        range.baseMipLevel = textureSubresourceRange.getBaseMipLevel();
        range.levelCount = textureSubresourceRange.getMipLevelCount() == TextureSubresourceRange::All
                               ? VK_REMAINING_MIP_LEVELS
                               : textureSubresourceRange.getMipLevelCount();
        range.baseArrayLayer = textureSubresourceRange.getBaseArrayLayer();
        range.layerCount = textureSubresourceRange.getArrayLayerCount() == TextureSubresourceRange::All
                               ? VK_REMAINING_MIP_LEVELS
                               : textureSubresourceRange.getArrayLayerCount();

        vk::ImageMemoryBarrier barrier{};

        barrier.oldLayout = Vulkan::Private::toVulkanImageLayout(current);
        barrier.newLayout = Vulkan::Private::toVulkanImageLayout(target);

        barrier.srcAccessMask = getAccessMask(current);
        barrier.dstAccessMask = getAccessMask(target);

        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;

        barrier.image = Texture::Private::getImage(texture);
        barrier.subresourceRange = range;

        return barrier;
    }

    vk::BufferMemoryBarrier CommandList::makeBufferBarrier(Buffer& buffer, ResourceState current, ResourceState target)
    {
        using namespace Private;

        vk::BufferMemoryBarrier barrier{};

        barrier.srcAccessMask = getAccessMask(current);
        barrier.dstAccessMask = getAccessMask(target);

        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;

        barrier.buffer = buffer.getVkBufferFrame();
        barrier.offset = 0;
        barrier.size = VK_WHOLE_SIZE;

        return barrier;
    }

    void CommandList::markResourceFrame(uint64_t submisionValue)
    {
        for (TrackedResource& resource : m_trackedResources)
        {
            std::visit(
                [submisionValue](auto& tracked)
                {
                    using T = std::decay_t<decltype(tracked)>;
                    if constexpr (std::is_same_v<T, Texture*> || std::is_same_v<T, Sampler*> ||
                                  std::is_same_v<T, GraphicPipeline*> || std::is_same_v<T, RenderTargets*>)
                    {
                        if (tracked)
                            tracked->setLastFrameUsed(submisionValue);
                    }
                    else if constexpr (std::is_same_v<T, std::pair<Buffer*, uint32_t>>)
                    {
                        if (tracked.first)
                            tracked.first->setLastFrameUsed(submisionValue, tracked.second);
                    }
                    else if constexpr (std::is_same_v<T, std::pair<DescriptorSet*, uint32_t>>)
                    {
                        if (tracked.first)
                            tracked.first->setLastFrameUsed(submisionValue, tracked.second);
                    }
                    else if constexpr (std::is_same_v<T, Private::StagingBuffer>)
                    {
                        tracked.setLastFrameUsed(submisionValue);
                    }
                },
                resource);
        }

        m_trackedResources.clear();
        m_lastSubmitedFrames[getRHI().getCurrentFrame()] = submisionValue;
    }

    void CommandList::trackResource(Texture& texture)
    {
        m_trackedResources.emplace_back(&texture);
    }

    void CommandList::trackResource(Sampler& sampler)
    {
        m_trackedResources.emplace_back(&sampler);
    }

    void CommandList::trackResource(Buffer& buffer)
    {
        m_trackedResources.emplace_back(std::in_place_type<std::pair<Buffer*, uint32_t>>, &buffer,
                                        buffer.getFrameAllocationIndex());
    }

    void CommandList::trackResource(GraphicPipeline& graphicPipeline)
    {
        m_trackedResources.emplace_back(&graphicPipeline);
    }

    void CommandList::trackResource(ComputePipeline& computePipeline)
    {
        m_trackedResources.emplace_back(&computePipeline);
    }

    void CommandList::trackResource(RenderTargets& renderTargets)
    {
        m_trackedResources.emplace_back(&renderTargets);

        // set submitted value
        for (Texture* texture : renderTargets.getColorAttachements())
        {
            if (texture)
                trackResource(*texture);
        }

        if (const std::optional<Texture*>& texture = renderTargets.getDepthAttachement())
        {
            if (texture)
                trackResource(**texture);
        }
    }

    void CommandList::trackResource(DescriptorSet& descriptorSet)
    {
        m_trackedResources.emplace_back(std::in_place_type<std::pair<DescriptorSet*, uint32_t>>, &descriptorSet,
                                        getRHI().getCurrentFrame());
    }

    void CommandList::trackResource(Private::StagingBuffer&& stagingBuffer)
    {
        m_trackedResources.emplace_back(std::move(stagingBuffer));
    }
} // namespace TiRHI::Vulkan
