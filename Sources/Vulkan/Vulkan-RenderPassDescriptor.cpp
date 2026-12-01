#include <Vulkan/Vulkan-RenderPassDescriptor.hpp>

#include <Titanium/Log.hpp>
#include <Vulkan/Vulkan-Device.hpp>
#include <Vulkan/Private/RHIToVulkan.hpp>

namespace TiRHI::Vulkan
{
    RenderPassDescriptor::RenderPassDescriptor(Device& device)
        : BaseRenderPassDescriptor(device)
    {
    }

    bool RenderPassDescriptor::build()
    {
        const auto& feat = getDevice().getFeaturesEnable();
        if (std::ranges::find(feat, AdapterFeatures::DynamicRendering) != feat.end())
        {
            return createRenderPass(getDevice().getNativeDevice());
        }

        return true;
    }

    bool RenderPassDescriptor::createRenderPass(vk::Device device)
    {
        const std::span colorAttachements = getColorAttachements();
        const std::optional depthAttachment = getDepthAttachement();
        const PipelineType accepetdPipeline = getAcceptedPipelineType();

        if (colorAttachements.empty() && !depthAttachment)
        {
            RHI_LOG_ERROR(std::format(L"Empty RenderTargets", getNameW()), RhiApi::Vulkan);
            return false;
        }

        std::vector<vk::AttachmentDescription> vkAttachmentDescriptions;
        vkAttachmentDescriptions.resize(colorAttachements.size() + (depthAttachment ? 1 : 0));
        std::vector<vk::AttachmentReference> vkColorAttachmentReferences;
        vkColorAttachmentReferences.resize(colorAttachements.size());

        for (size_t i = 0; i < colorAttachements.size(); i++)
        {
            const AttachmentDescriptor& attachmentDescription = colorAttachements[i];
            vk::AttachmentDescription& vkAttachmentDescription = vkAttachmentDescriptions[i];
            vkAttachmentDescription.format = Private::toVulkan(attachmentDescription.format);
            vkAttachmentDescription.samples = vk::SampleCountFlagBits::e1; // TODO
            vkAttachmentDescription.loadOp = Private::toVulkanAttachementLoadOp(attachmentDescription.loadOp);
            vkAttachmentDescription.storeOp = Private::toVulkanAttachementStoreOp(attachmentDescription.storeOp);
            vkAttachmentDescription.stencilLoadOp =
                Private::toVulkanAttachementLoadOp(attachmentDescription.stencilLoadOp);
            vkAttachmentDescription.stencilStoreOp =
                Private::toVulkanAttachementStoreOp(attachmentDescription.stencilStoreOp);

            const vk::ImageLayout layout = vk::ImageLayout::eColorAttachmentOptimal;

            vkAttachmentDescription.initialLayout = layout;
            vkAttachmentDescription.finalLayout = layout;
            vk::AttachmentReference& attachmentReference = vkColorAttachmentReferences[i];
            attachmentReference.layout = layout;
            attachmentReference.attachment = static_cast<uint32_t>(i);
        }

        vk::AttachmentReference vkDepthAttachmentReference{};

        if (depthAttachment)
        {
            const uint32_t depthIndex = static_cast<uint32_t>(colorAttachements.size());

            const AttachmentDescriptor& attachment = *depthAttachment;
            vk::AttachmentDescription& vkAttachment = vkAttachmentDescriptions[depthIndex];

            bool isReading = attachment.loadOp == LoadOp::LoadOp;
            bool isWritting = attachment.storeOp == StoreOp::Store;

            vkAttachment.format = Private::toVulkan(attachment.format);
            vkAttachment.samples = vk::SampleCountFlagBits::e1; // TODO
            vkAttachment.loadOp = Private::toVulkanAttachementLoadOp(attachment.loadOp);
            vkAttachment.storeOp = Private::toVulkanAttachementStoreOp(attachment.storeOp);
            vkAttachment.stencilLoadOp = Private::toVulkanAttachementLoadOp(attachment.stencilLoadOp);
            vkAttachment.stencilStoreOp = Private::toVulkanAttachementStoreOp(attachment.stencilStoreOp);

            vkDepthAttachmentReference.attachment = depthIndex;

            if (!isReading && !isWritting)
                return false;

            const vk::ImageLayout layout = isWritting ? vk::ImageLayout::eDepthStencilAttachmentOptimal
                                                      : vk::ImageLayout::eDepthStencilReadOnlyOptimal;

            vkAttachment.initialLayout = layout;
            vkAttachment.finalLayout = layout;
            vkDepthAttachmentReference.layout = layout;
        }

        vk::SubpassDescription subpassDesc{};
        subpassDesc.pipelineBindPoint = Private::toPipelineBindPoint(accepetdPipeline);
        subpassDesc.colorAttachmentCount = static_cast<uint32_t>(vkColorAttachmentReferences.size());
        subpassDesc.pColorAttachments =
            vkColorAttachmentReferences.empty() ? nullptr : vkColorAttachmentReferences.data();

        if (depthAttachment)
        {
            subpassDesc.pDepthStencilAttachment = &vkDepthAttachmentReference;
        }


        vk::RenderPassCreateInfo renderPassInfo{};
        renderPassInfo.attachmentCount = static_cast<uint32_t>(vkAttachmentDescriptions.size());
        renderPassInfo.pAttachments = vkAttachmentDescriptions.data();
        renderPassInfo.subpassCount = 1u;
        renderPassInfo.pSubpasses = &subpassDesc;

        m_renderPass = device.createRenderPassUnique(renderPassInfo);

        if (m_renderPass)
        {
            vk::DebugUtilsObjectNameInfoEXT nameInfo{};
            nameInfo.objectType = vk::ObjectType::eRenderPass;
            nameInfo.objectHandle = reinterpret_cast<uint64_t>(static_cast<VkRenderPass>(m_renderPass.get()));
            nameInfo.pObjectName = getName().data();

            getDevice().getNativeDevice().setDebugUtilsObjectNameEXT(nameInfo);
        }

        return m_renderPass.get() != VK_NULL_HANDLE;
    }
} // namespace TiRHI::Vulkan
