#include <Private/RHIToVulkan.hpp>
#include <Titanium/Log.hpp>

namespace TiRHI::Vulkan::Private
{
    vk::Format toVulkan(TiRHI::Format format)
    {
        switch (format)
        {
        case TiRHI::Format::R8UNorm:
            return vk::Format::eR8Unorm;

        case TiRHI::Format::R8G8UNorm:
            return vk::Format::eR8G8Unorm;

        case TiRHI::Format::R8G8B8A8UNorm:
            return vk::Format::eR8G8B8A8Unorm;

        case TiRHI::Format::R8G8B8A8UNormSRGB:
            return vk::Format::eR8G8B8A8Srgb;

        case TiRHI::Format::B8G8R8A8UNorm:
            return vk::Format::eB8G8R8A8Unorm;

        case TiRHI::Format::B8G8R8A8UNormSRGB:
            return vk::Format::eB8G8R8A8Srgb;

        case TiRHI::Format::R16Float:
            return vk::Format::eR16Sfloat;

        case TiRHI::Format::R16G16Float:
            return vk::Format::eR16G16Sfloat;

        case TiRHI::Format::R16G16B16A16Float:
            return vk::Format::eR16G16B16A16Sfloat;

        case TiRHI::Format::R32Float:
            return vk::Format::eR32Sfloat;

        case TiRHI::Format::R32G32Float:
            return vk::Format::eR32G32Sfloat;

        case TiRHI::Format::R32G32B32Float:
            return vk::Format::eR32G32B32Sfloat;

        case TiRHI::Format::R32G32B32A32Float:
            return vk::Format::eR32G32B32A32Sfloat;

        case TiRHI::Format::R32UInt:
            return vk::Format::eR32Uint;

        case TiRHI::Format::R32G32UInt:
            return vk::Format::eR32G32Uint;

        case TiRHI::Format::R32G32B32A32UInt:
            return vk::Format::eR32G32B32A32Uint;

        case TiRHI::Format::D16UNorm:
            return vk::Format::eD16Unorm;

        case TiRHI::Format::D24UNormS8UInt:
            return vk::Format::eD24UnormS8Uint;

        case TiRHI::Format::D32Float:
            return vk::Format::eD32Sfloat;

        case TiRHI::Format::D32FloatS8UInt:
            return vk::Format::eD32SfloatS8Uint;

        default:
            RHI_LOG_ERROR(L"Unsupported Vulkan format", RhiApi::Vulkan);
            return vk::Format::eUndefined;
        }
    }

    vk::ImageLayout toVulkanImageLayout(ResourceState resourceState)
    {
        switch (resourceState)
        {
        case ResourceState::Undefined:
            return vk::ImageLayout::eUndefined;

        case ResourceState::Common:
            return vk::ImageLayout::eGeneral;

        case ResourceState::ShaderResource:
            return vk::ImageLayout::eShaderReadOnlyOptimal;

        case ResourceState::UnorderedAccess:
            return vk::ImageLayout::eGeneral;

        case ResourceState::RenderTarget:
            return vk::ImageLayout::eColorAttachmentOptimal;

        case ResourceState::DepthWrite:
            return vk::ImageLayout::eDepthStencilAttachmentOptimal;

        case ResourceState::DepthRead:
            return vk::ImageLayout::eDepthStencilReadOnlyOptimal;

        case ResourceState::CopySource:
            return vk::ImageLayout::eTransferSrcOptimal;

        case ResourceState::CopyDestination:
            return vk::ImageLayout::eTransferDstOptimal;

        case ResourceState::Present:
            return vk::ImageLayout::ePresentSrcKHR;

        // Buffer-only states: invalid for VkImageLayout
        case ResourceState::VertexBuffer:
        case ResourceState::IndexBuffer:
        case ResourceState::ConstantBuffer:
        case ResourceState::IndirectArgument:
            assert(false && "Buffer ResourceState has no Vulkan image layout");
            RHI_LOG_ERROR(L"Buffer ResourceState has no Vulkan image layout", RhiApi::Vulkan);
            return vk::ImageLayout::eUndefined;

        default:
            assert(false && "Unsupported ResourceState");
            RHI_LOG_ERROR(
                std::format(L"Unsupported ResourceState {}", std::to_wstring(static_cast<int>(resourceState))),
                RhiApi::Vulkan);
            return vk::ImageLayout::eUndefined;
        }
    }

    vk::AttachmentLoadOp toVulkanAttachementLoadOp(LoadOp loadOp)
    {
        switch (loadOp)
        {
        case TiRHI::LoadOp::LoadOp:
            return vk::AttachmentLoadOp::eLoad;
        case TiRHI::LoadOp::Clear:
            return vk::AttachmentLoadOp::eClear;
        case TiRHI::LoadOp::DontCare:
            return vk::AttachmentLoadOp::eDontCare;
        default:
            RHI_LOG_ERROR(L"Unsupported Vulkan AttachmentLoadOp", RhiApi::Vulkan);
            return vk::AttachmentLoadOp::eNone;
        }

        return vk::AttachmentLoadOp::eNone;
    }

    vk::AttachmentStoreOp toVulkanAttachementStoreOp(StoreOp storeOp)
    {
        switch (storeOp)
        {
        case TiRHI::StoreOp::Store:
            return vk::AttachmentStoreOp::eStore;
        case TiRHI::StoreOp::DontCare:
            return vk::AttachmentStoreOp::eNone;
        case TiRHI::StoreOp::None:
            return vk::AttachmentStoreOp::eNone;
        default:
            RHI_LOG_ERROR(L"Unsupported Vulkan AttachmentLoadOp", RhiApi::Vulkan);
            return vk::AttachmentStoreOp::eNone;
        }

        return vk::AttachmentStoreOp::eNone;
    }

    vk::PipelineBindPoint toPipelineBindPoint(PipelineType type)
    {
        switch (type)
        {
        case PipelineType::Graphics:
            return vk::PipelineBindPoint::eGraphics;

        case PipelineType::Compute:
            return vk::PipelineBindPoint::eCompute;

        case PipelineType::RayTracing:
            return vk::PipelineBindPoint::eRayTracingKHR;
        }

        RHI_LOG_ERROR(std::format(L"Unsupported Vulkan PipelineBindPoint {}", static_cast<int>(type)), RhiApi::Vulkan);
        return vk::PipelineBindPoint::eGraphics;
    }

    vk::AccessFlags getAccessMask(ResourceState state)
    {
        switch (state)
        {
        case ResourceState::Undefined:
        case ResourceState::Present:
            return {};

        case ResourceState::Common:
            return vk::AccessFlagBits::eMemoryRead | vk::AccessFlagBits::eMemoryWrite;

        case ResourceState::VertexBuffer:
            return vk::AccessFlagBits::eVertexAttributeRead;

        case ResourceState::IndexBuffer:
            return vk::AccessFlagBits::eIndexRead;

        case ResourceState::ConstantBuffer:
            return vk::AccessFlagBits::eUniformRead;

        case ResourceState::ShaderResource:
            return vk::AccessFlagBits::eShaderRead;

        case ResourceState::UnorderedAccess:
            return vk::AccessFlagBits::eShaderRead | vk::AccessFlagBits::eShaderWrite;

        case ResourceState::RenderTarget:
            return vk::AccessFlagBits::eColorAttachmentRead | vk::AccessFlagBits::eColorAttachmentWrite;

        case ResourceState::DepthWrite:
            return vk::AccessFlagBits::eDepthStencilAttachmentRead | vk::AccessFlagBits::eDepthStencilAttachmentWrite;

        case ResourceState::DepthRead:
            return vk::AccessFlagBits::eDepthStencilAttachmentRead;

        case ResourceState::CopySource:
            return vk::AccessFlagBits::eTransferRead;

        case ResourceState::CopyDestination:
            return vk::AccessFlagBits::eTransferWrite;

        case ResourceState::IndirectArgument:
            return vk::AccessFlagBits::eIndirectCommandRead;
        }

        RHI_LOG_ERROR(std::format(L"Unsupported RHI State {}", toWString(state)), RhiApi::Vulkan);

        return {};
    }

    vk::ImageLayout getImageLayout(ResourceState state)
    {
        switch (state)
        {
        case TiRHI::ResourceState::Undefined:
            return vk::ImageLayout::eUndefined;
        case TiRHI::ResourceState::Common:
            return vk::ImageLayout::eGeneral;
        case TiRHI::ResourceState::VertexBuffer:
        case TiRHI::ResourceState::IndexBuffer:
        case TiRHI::ResourceState::ConstantBuffer:
        case TiRHI::ResourceState::ShaderResource:
            return vk::ImageLayout::eReadOnlyOptimal;
        case TiRHI::ResourceState::UnorderedAccess:
            return vk::ImageLayout::eGeneral;
        case TiRHI::ResourceState::RenderTarget:
            return vk::ImageLayout::eColorAttachmentOptimal;
        case TiRHI::ResourceState::DepthWrite:
            return vk::ImageLayout::eDepthStencilAttachmentOptimal;
        case TiRHI::ResourceState::DepthRead:
            return vk::ImageLayout::eDepthStencilReadOnlyOptimal;
        case TiRHI::ResourceState::CopySource:
            return vk::ImageLayout::eTransferSrcOptimal;
        case TiRHI::ResourceState::CopyDestination:
            return vk::ImageLayout::eTransferDstOptimal;
        case TiRHI::ResourceState::IndirectArgument:
            break;
        case TiRHI::ResourceState::Present:
            return vk::ImageLayout::ePresentSrcKHR;
        }

        RHI_LOG_ERROR(std::format(L"Unsupported RHI State to vk::imageLayout, State = {}", toWString(state)),
                      RhiApi::Vulkan);
        return vk::ImageLayout::eUndefined;
    }

    vk::PrimitiveTopology toVulkan(PrimitiveTopology primitiveTopology)
    {
        switch (primitiveTopology)
        {
        case PrimitiveTopology::PointList:
            return vk::PrimitiveTopology::ePointList;
        case PrimitiveTopology::LineList:
            return vk::PrimitiveTopology::eLineList;
        case PrimitiveTopology::LineStrip:
            return vk::PrimitiveTopology::eLineStrip;
        case PrimitiveTopology::TriangleList:
            return vk::PrimitiveTopology::eTriangleList;
        case PrimitiveTopology::TriangleStrip:
            return vk::PrimitiveTopology::eTriangleStrip;
        case PrimitiveTopology::LineListAdjacency:
            return vk::PrimitiveTopology::eLineListWithAdjacency;
        case PrimitiveTopology::LineStripAdjacency:
            return vk::PrimitiveTopology::eLineStripWithAdjacency;
        case PrimitiveTopology::TriangleListAdjacency:
            return vk::PrimitiveTopology::eTriangleListWithAdjacency;
        case PrimitiveTopology::TriangleStripAdjacency:
            return vk::PrimitiveTopology::eTriangleStripWithAdjacency;
        case PrimitiveTopology::PatchList:
            return vk::PrimitiveTopology::ePatchList;
        default:
            RHI_LOG_ERROR(std::format(L"Unsupported RHI PrimitiveTopology to vk::PrimitiveTopology, Topology = {}",
                                      toWString(primitiveTopology)),
                          RhiApi::Vulkan);
            return vk::PrimitiveTopology::eTriangleList;
        }
        return vk::PrimitiveTopology::eTriangleList;
    }

    vk::PolygonMode toVulkan(PolygonMode polygonMode)
    {
        switch (polygonMode)
        {
        case PolygonMode::Fill:
            return vk::PolygonMode::eFill;
        case PolygonMode::Line:
            return vk::PolygonMode::eLine;
        case PolygonMode::Point:
            return vk::PolygonMode::ePoint;
        default:
            RHI_LOG_ERROR(std::format(L"Unsupported RHI PolygonMode, Mode = {}", toWString(polygonMode)),
                          RhiApi::Vulkan);
            return vk::PolygonMode::eFill;
        }
        return vk::PolygonMode::eFill;
    }

    vk::CullModeFlags toVulkan(CullModeFlag cullModeFlag)
    {
        vk::CullModeFlags flags{};

        if ((cullModeFlag & CullModeFlag::Front) != CullModeFlag::None)
            flags |= vk::CullModeFlagBits::eFront;

        if ((cullModeFlag & CullModeFlag::Back) != CullModeFlag::None)
            flags |= vk::CullModeFlagBits::eBack;

        return flags;
    }

    vk::FrontFace toVulkan(FrontFace frontFace)
    {
        switch (frontFace)
        {
        case FrontFace::CounterClockwise:
            return vk::FrontFace::eCounterClockwise;
        case FrontFace::Clockwise:
            return vk::FrontFace::eClockwise;
        default:
            RHI_LOG_ERROR(std::format(L"Unsupported RHI FrontFace, Face = {}", toWString(frontFace)), RhiApi::Vulkan);
            return vk::FrontFace::eCounterClockwise;
        }
    }

    vk::Filter toVulkan(Filter filter)
    {
        switch (filter)
        {
        case TiRHI::Filter::Nearest:
            return vk::Filter::eNearest;
        case TiRHI::Filter::Linear:
            return vk::Filter::eLinear;
        default:
            break;
        }
        RHI_LOG_ERROR(std::format(L"Unsupported RHI Filter, Filer = {}", toWString(filter)), RhiApi::Vulkan);
        return vk::Filter::eNearest;
    }

    vk::SamplerMipmapMode toVulkanSamplerMipMapMode(Filter filter)
    {
        switch (filter)
        {
        case TiRHI::Filter::Nearest:
            return vk::SamplerMipmapMode::eNearest;
        case TiRHI::Filter::Linear:
            return vk::SamplerMipmapMode::eLinear;
        default:
            break;
        }
        RHI_LOG_ERROR(std::format(L"Unsupported RHI Filter, Filer = {}", toWString(filter)), RhiApi::Vulkan);
        return vk::SamplerMipmapMode::eNearest;
    }

    vk::SamplerAddressMode toVulkan(SamplerAddressMode samplerAddressMode)
    {
        switch (samplerAddressMode)
        {
        case TiRHI::SamplerAddressMode::Repeat:
            return vk::SamplerAddressMode::eRepeat;
        case TiRHI::SamplerAddressMode::MirroredRepeat:
            return vk::SamplerAddressMode::eMirroredRepeat;
        case TiRHI::SamplerAddressMode::ClampToEdge:
            return vk::SamplerAddressMode::eClampToEdge;
        case TiRHI::SamplerAddressMode::ClampToBorder:
            return vk::SamplerAddressMode::eClampToBorder;
        case TiRHI::SamplerAddressMode::MirrorClampToEdge:
            return vk::SamplerAddressMode::eMirrorClampToEdge;
        default:
            break;
        }
        RHI_LOG_ERROR(
            std::format(L"Unsupported RHI SamplerAddressMode, SamplerAddressMode = {}", toWString(samplerAddressMode)),
            RhiApi::Vulkan);
        return vk::SamplerAddressMode::eRepeat;
    }

    vk::CompareOp toVulkan(CompareOp compareOp)
    {
        switch (compareOp)
        {
        case TiRHI::CompareOp::Never:
            return vk::CompareOp::eNever;
        case TiRHI::CompareOp::Less:
            return vk::CompareOp::eLess;
        case TiRHI::CompareOp::Equal:
            return vk::CompareOp::eEqual;
        case TiRHI::CompareOp::LessOrEqual:
            return vk::CompareOp::eLessOrEqual;
        case TiRHI::CompareOp::Greater:
            return vk::CompareOp::eGreater;
        case TiRHI::CompareOp::NotEqual:
            return vk::CompareOp::eNotEqual;
        case TiRHI::CompareOp::GreaterOrEqual:
            return vk::CompareOp::eGreaterOrEqual;
        case TiRHI::CompareOp::Always:
            return vk::CompareOp::eAlways;
        default:
            break;
        }

        return vk::CompareOp::eLess;
    }

    vk::ShaderStageFlags toVulkan(ShaderStageFlags shaderStageFlags)
    {
        vk::ShaderStageFlags flags{};

        if ((shaderStageFlags & ShaderStageFlags::Vertex) != ShaderStageFlags::None)
            flags |= vk::ShaderStageFlagBits::eVertex;

        if ((shaderStageFlags & ShaderStageFlags::Hull) != ShaderStageFlags::None)
            flags |= vk::ShaderStageFlagBits::eTessellationControl;

        if ((shaderStageFlags & ShaderStageFlags::Domain) != ShaderStageFlags::None)
            flags |= vk::ShaderStageFlagBits::eTessellationEvaluation;

        if ((shaderStageFlags & ShaderStageFlags::Geometry) != ShaderStageFlags::None)
            flags |= vk::ShaderStageFlagBits::eGeometry;

        if ((shaderStageFlags & ShaderStageFlags::Pixel) != ShaderStageFlags::None)
            flags |= vk::ShaderStageFlagBits::eFragment;

        if ((shaderStageFlags & ShaderStageFlags::Compute) != ShaderStageFlags::None)
            flags |= vk::ShaderStageFlagBits::eCompute;

        if ((shaderStageFlags & ShaderStageFlags::Amplification) != ShaderStageFlags::None)
            flags |= vk::ShaderStageFlagBits::eTaskEXT;

        if ((shaderStageFlags & ShaderStageFlags::Mesh) != ShaderStageFlags::None)
            flags |= vk::ShaderStageFlagBits::eMeshEXT;

        return flags;
    }

    vk::ImageUsageFlags toVulkan(TextureFlags textureFlags, vk::ImageAspectFlags aspectFlag)
    {
        vk::ImageUsageFlags flags{};

        if ((textureFlags & TextureFlags::ShaderResource) != TextureFlags::None)
            flags |= vk::ImageUsageFlagBits::eSampled;

        if ((textureFlags & TextureFlags::RenderTarget) != TextureFlags::None)
        {
            if (aspectFlag & vk::ImageAspectFlagBits::eColor)
                flags |= vk::ImageUsageFlagBits::eColorAttachment;
            if (aspectFlag & vk::ImageAspectFlagBits::eDepth || aspectFlag & vk::ImageAspectFlagBits::eStencil)
                flags |= vk::ImageUsageFlagBits::eDepthStencilAttachment;
        }

        if ((textureFlags & TextureFlags::UnorderedAccess) != TextureFlags::None)
            flags |= vk::ImageUsageFlagBits::eStorage;

        if ((textureFlags & TextureFlags::CopySource) != TextureFlags::None)
            flags |= vk::ImageUsageFlagBits::eTransferSrc;

        if ((textureFlags & TextureFlags::CopyDestination) != TextureFlags::None)
            flags |= vk::ImageUsageFlagBits::eTransferDst;

        if ((textureFlags & TextureFlags::GenerateMipmaps) != TextureFlags::None)
        {
            flags |= vk::ImageUsageFlagBits::eTransferDst;
            flags |= vk::ImageUsageFlagBits::eTransferSrc;
        }

        return flags;
    }

    vk::ImageAspectFlags imageAspectFlagBitsFromFormat(Format format)
    {
        switch (format)
        {
        case Format::D16UNorm:
        case Format::D32Float:
            return vk::ImageAspectFlagBits::eDepth;

        case Format::D24UNormS8UInt:
        case Format::D32FloatS8UInt:
            return vk::ImageAspectFlagBits::eDepth | vk::ImageAspectFlagBits::eStencil;

        case Format::R8UNorm:
        case Format::R8G8UNorm:
        case Format::R8G8B8A8UNorm:
        case Format::R8G8B8A8UNormSRGB:
        case Format::B8G8R8A8UNorm:
        case Format::B8G8R8A8UNormSRGB:
        case Format::R16Float:
        case Format::R16G16Float:
        case Format::R16G16B16A16Float:
        case Format::R32Float:
        case Format::R32G32Float:
        case Format::R32G32B32A32Float:
        case Format::R32UInt:
        case Format::R32G32UInt:
        case Format::R32G32B32A32UInt:
            return vk::ImageAspectFlagBits::eColor;

        default:
            RHI_LOG_ERROR(
                std::format(L"Unsupported RHI Format for Vulkan image aspect, Format = {}", toWString(format)),
                RhiApi::Vulkan);

            return {};
        }
    }

    vk::BufferUsageFlags toVulkan(BufferUsage usage)
    {
        vk::BufferUsageFlags flags{};

        if ((usage & BufferUsage::Vertex) != BufferUsage::None)
            flags |= vk::BufferUsageFlagBits::eVertexBuffer;

        if ((usage & BufferUsage::Index) != BufferUsage::None)
            flags |= vk::BufferUsageFlagBits::eIndexBuffer;

        if ((usage & BufferUsage::Constant) != BufferUsage::None)
            flags |= vk::BufferUsageFlagBits::eUniformBuffer;

        if ((usage & BufferUsage::Structured) != BufferUsage::None)
            flags |= vk::BufferUsageFlagBits::eStorageBuffer;

        if ((usage & BufferUsage::Raw) != BufferUsage::None)
            flags |= vk::BufferUsageFlagBits::eStorageBuffer;

        if ((usage & BufferUsage::Indirect) != BufferUsage::None)
            flags |= vk::BufferUsageFlagBits::eIndirectBuffer;

        if ((usage & BufferUsage::CopySource) != BufferUsage::None)
            flags |= vk::BufferUsageFlagBits::eTransferSrc;

        if ((usage & BufferUsage::CopyDestination) != BufferUsage::None)
            flags |= vk::BufferUsageFlagBits::eTransferDst;

        return flags;
    }

    vk::VertexInputRate toVulkan(VertexInputRate vertexInputRate)
    {
        switch (vertexInputRate)
        {
        case TiRHI::VertexInputRate::Vertex:
            return vk::VertexInputRate::eVertex;
        case TiRHI::VertexInputRate::Instance:
            return vk::VertexInputRate::eInstance;
        default:
            RHI_LOG_FATAL(std::format(L"Unsupported RHI VertexInputRate for vk::VertexInputRate, VertexInputRate = {}",
                                      toWString(vertexInputRate)),
                          RhiApi::Vulkan);
        }

        return {};
    }

    vk::VertexInputBindingDescription toVulkan(const VertexBindingDescription& vertexBindingDescription)
    {
        vk::VertexInputBindingDescription vertexInputBindingDescription{};
        vertexInputBindingDescription.setBinding(vertexBindingDescription.binding)
            .setInputRate(toVulkan(vertexBindingDescription.vertexInputRate))
            .setStride(vertexBindingDescription.stride);

        return vertexInputBindingDescription;
    }

    vk::VertexInputAttributeDescription toVulkan(const VertexInputAttributeDescription& vertexInputAttributeDescription)
    {
        vk::VertexInputAttributeDescription vkVertexInputAttributeDescription{};
        vkVertexInputAttributeDescription.setBinding(vertexInputAttributeDescription.binding);
        vkVertexInputAttributeDescription.setFormat(toVulkan(vertexInputAttributeDescription.format))
            .setLocation(vertexInputAttributeDescription.location)
            .setOffset(vertexInputAttributeDescription.offset);

        return vkVertexInputAttributeDescription;
    }

    vk::IndexType toVulkan(IndexType indexType)
    {
        switch (indexType)
        {
        case TiRHI::IndexType::UInt16:
            return vk::IndexType::eUint16;
        case TiRHI::IndexType::UInt32:
            return vk::IndexType::eUint32;
        default:
            RHI_LOG_FATAL(
                std::format(L"Unsupported RHI IndexType for vk::IndexType, IndexType = {}", toWString(indexType)),
                RhiApi::Vulkan);
            break;
        }

        return {};
    }

    vk::Rect2D toVulkan(Rect2D rect)
    {
        vk::Rect2D vkRect{};
        vkRect.offset.x = rect.offset.x;
        vkRect.offset.y = rect.offset.y;
        vkRect.extent.width = rect.extend.width;
        vkRect.extent.height = rect.extend.height;

        return vkRect;
    }

}
