#include <Private/RhiToDirectX12.hpp>

#include <format>
#include <limits>
#include <Titanium/Log.hpp>

namespace TiRHI::DirectX12::Private
{
    DXGI_FORMAT toDirectX12(Format format)
    {
        switch (format)
        {
        case Format::R8UNorm:
            return DXGI_FORMAT_R8_UNORM;

        case Format::R8G8UNorm:
            return DXGI_FORMAT_R8G8_UNORM;

        case Format::R8G8B8A8UNorm:
            return DXGI_FORMAT_R8G8B8A8_UNORM;

        case Format::R8G8B8A8UNormSRGB:
            return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;

        case Format::B8G8R8A8UNorm:
            return DXGI_FORMAT_B8G8R8A8_UNORM;

        case Format::B8G8R8A8UNormSRGB:
            return DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;

        case Format::R16Float:
            return DXGI_FORMAT_R16_FLOAT;

        case Format::R16G16Float:
            return DXGI_FORMAT_R16G16_FLOAT;

        case Format::R16G16B16A16Float:
            return DXGI_FORMAT_R16G16B16A16_FLOAT;

        case Format::R32Float:
            return DXGI_FORMAT_R32_FLOAT;

        case Format::R32G32Float:
            return DXGI_FORMAT_R32G32_FLOAT;

        case Format::R32G32B32Float:
            return DXGI_FORMAT_R32G32B32_FLOAT;

        case Format::R32G32B32A32Float:
            return DXGI_FORMAT_R32G32B32A32_FLOAT;

        case Format::R32UInt:
            return DXGI_FORMAT_R32_UINT;

        case Format::R32G32UInt:
            return DXGI_FORMAT_R32G32_UINT;

        case Format::R32G32B32A32UInt:
            return DXGI_FORMAT_R32G32B32A32_UINT;

        case Format::D16UNorm:
            return DXGI_FORMAT_D16_UNORM;

        case Format::D24UNormS8UInt:
            return DXGI_FORMAT_D24_UNORM_S8_UINT;

        case Format::D32Float:
            return DXGI_FORMAT_D32_FLOAT;

        case Format::D32FloatS8UInt:
            return DXGI_FORMAT_D32_FLOAT_S8X24_UINT;

        default:
        {
            RHI_LOG_ERROR(std::format(L"Unsupported format '{}' for DirectX 12 conversion.", toWString(format)),
                          RhiApi::DirectX12);
            return DXGI_FORMAT_UNKNOWN;
        }
        }
        return DXGI_FORMAT_UNKNOWN;
    }

    D3D12_SHADER_VISIBILITY toDirectX12(ShaderStageFlags flag)
    {
        const uint32_t value = static_cast<uint32_t>(flag);

        switch (value)
        {
        case static_cast<uint32_t>(ShaderStageFlags::Vertex):
            return D3D12_SHADER_VISIBILITY_VERTEX;

        case static_cast<uint32_t>(ShaderStageFlags::Hull):
            return D3D12_SHADER_VISIBILITY_HULL;

        case static_cast<uint32_t>(ShaderStageFlags::Domain):
            return D3D12_SHADER_VISIBILITY_DOMAIN;

        case static_cast<uint32_t>(ShaderStageFlags::Geometry):
            return D3D12_SHADER_VISIBILITY_GEOMETRY;

        case static_cast<uint32_t>(ShaderStageFlags::Pixel):
            return D3D12_SHADER_VISIBILITY_PIXEL;

        case static_cast<uint32_t>(ShaderStageFlags::Amplification):
            return D3D12_SHADER_VISIBILITY_AMPLIFICATION;

        case static_cast<uint32_t>(ShaderStageFlags::Mesh):
            return D3D12_SHADER_VISIBILITY_MESH;

        default:
            // Compute, RayTracing, and multi-stage masks.
            return D3D12_SHADER_VISIBILITY_ALL;
        }

        return D3D12_SHADER_VISIBILITY_ALL;
    }

    D3D12_RENDER_PASS_BEGINNING_ACCESS_TYPE toDirectX12(LoadOp loadOp)
    {
        switch (loadOp)
        {
        case LoadOp::LoadOp:
            return D3D12_RENDER_PASS_BEGINNING_ACCESS_TYPE_PRESERVE;

        case LoadOp::Clear:
            return D3D12_RENDER_PASS_BEGINNING_ACCESS_TYPE_CLEAR;

        case LoadOp::DontCare:
            return D3D12_RENDER_PASS_BEGINNING_ACCESS_TYPE_DISCARD;
        }

        RHI_LOG_ERROR(std::format(L"Unsupported LoadOp '{}' for DirectX 12 conversion.", toWString(loadOp)),
                      RhiApi::DirectX12);

        return {};
    }

    D3D12_RENDER_PASS_ENDING_ACCESS_TYPE toDirectX12(StoreOp storeOp)
    {
        switch (storeOp)
        {
        case StoreOp::Store:
            return D3D12_RENDER_PASS_ENDING_ACCESS_TYPE_PRESERVE;

        case StoreOp::DontCare:
            return D3D12_RENDER_PASS_ENDING_ACCESS_TYPE_DISCARD;

        case StoreOp::None:
            return D3D12_RENDER_PASS_ENDING_ACCESS_TYPE_NO_ACCESS;
        }

        RHI_LOG_ERROR(std::format(L"Unsupported StoreOp '{}' for DirectX 12 conversion.", toWString(storeOp)),
                      RhiApi::DirectX12);
        return {};
    }

    D3D12_RESOURCE_STATES toDirectX12(ResourceState state)
    {
        switch (state)
        {
        case ResourceState::Undefined:
            return D3D12_RESOURCE_STATE_COMMON;

        case ResourceState::Common:
            return D3D12_RESOURCE_STATE_COMMON;

        case ResourceState::VertexBuffer:
            return D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER;

        case ResourceState::IndexBuffer:
            return D3D12_RESOURCE_STATE_INDEX_BUFFER;

        case ResourceState::ConstantBuffer:
            return D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER;

        case ResourceState::ShaderResource:
            return D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE;

        case ResourceState::UnorderedAccess:
            return D3D12_RESOURCE_STATE_UNORDERED_ACCESS;

        case ResourceState::RenderTarget:
            return D3D12_RESOURCE_STATE_RENDER_TARGET;

        case ResourceState::DepthWrite:
            return D3D12_RESOURCE_STATE_DEPTH_WRITE;

        case ResourceState::DepthRead:
            return D3D12_RESOURCE_STATE_DEPTH_READ;

        case ResourceState::CopySource:
            return D3D12_RESOURCE_STATE_COPY_SOURCE;

        case ResourceState::CopyDestination:
            return D3D12_RESOURCE_STATE_COPY_DEST;

        case ResourceState::IndirectArgument:
            return D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT;

        case ResourceState::Present:
            return D3D12_RESOURCE_STATE_PRESENT;
        }

        RHI_LOG_ERROR(L"Unsupported resource state for DirectX 12 conversion.", RhiApi::DirectX12);

        return D3D12_RESOURCE_STATE_COMMON;
    }

    D3D_PRIMITIVE_TOPOLOGY toDirectX12(PrimitiveTopology primitiveTopology)
    {
        switch (primitiveTopology)
        {
        case PrimitiveTopology::PointList:
            return D3D_PRIMITIVE_TOPOLOGY_POINTLIST;
        case PrimitiveTopology::LineList:
            return D3D_PRIMITIVE_TOPOLOGY_LINELIST;
        case PrimitiveTopology::LineStrip:
            return D3D_PRIMITIVE_TOPOLOGY_LINESTRIP;
        case PrimitiveTopology::TriangleList:
            return D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        case PrimitiveTopology::TriangleStrip:
            return D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
        case PrimitiveTopology::LineListAdjacency:
            return D3D_PRIMITIVE_TOPOLOGY_LINELIST_ADJ;
        case PrimitiveTopology::LineStripAdjacency:
            return D3D_PRIMITIVE_TOPOLOGY_LINESTRIP_ADJ;
        case PrimitiveTopology::TriangleListAdjacency:
            return D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST_ADJ;
        case PrimitiveTopology::TriangleStripAdjacency:
            return D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP_ADJ;
        case PrimitiveTopology::PatchList:
            // Requires the patch control point count (1–32).
            return D3D_PRIMITIVE_TOPOLOGY_1_CONTROL_POINT_PATCHLIST;
        default:
            RHI_LOG_ERROR(
                std::format(L"Unsupported RHI PrimitiveTopology, Topology = {}", toWString(primitiveTopology)),
                RhiApi::DirectX12);
            return D3D_PRIMITIVE_TOPOLOGY_UNDEFINED;
        }
    }

    D3D12_PRIMITIVE_TOPOLOGY_TYPE toDirectX12TopologyType(PrimitiveTopology primitiveTopology)
    {
        switch (primitiveTopology)
        {
        case PrimitiveTopology::PointList:
            return D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT;

        case PrimitiveTopology::LineList:
        case PrimitiveTopology::LineStrip:
        case PrimitiveTopology::LineListAdjacency:
        case PrimitiveTopology::LineStripAdjacency:
            return D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;

        case PrimitiveTopology::TriangleList:
        case PrimitiveTopology::TriangleStrip:
        case PrimitiveTopology::TriangleListAdjacency:
        case PrimitiveTopology::TriangleStripAdjacency:
            return D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

        case PrimitiveTopology::PatchList:
            return D3D12_PRIMITIVE_TOPOLOGY_TYPE_PATCH;

        default:
            return D3D12_PRIMITIVE_TOPOLOGY_TYPE_UNDEFINED;
        }
    }

    D3D12_FILL_MODE toDirectX12(PolygonMode polygonMode)
    {
        switch (polygonMode)
        {
        case PolygonMode::Fill:
            return D3D12_FILL_MODE_SOLID;
        case PolygonMode::Line:
            return D3D12_FILL_MODE_WIREFRAME;
        default:
            RHI_LOG_ERROR(std::format(L"Unsupported RHI PolygonMode, Mode = {}", toWString(polygonMode)),
                          RhiApi::DirectX12);
            return D3D12_FILL_MODE_SOLID;
        }
    }

    D3D12_CULL_MODE toDirectX12(CullModeFlag cullModeFlag)
    {
        switch (cullModeFlag)
        {
        case CullModeFlag::None:
            return D3D12_CULL_MODE_NONE;
        case CullModeFlag::Front:
            return D3D12_CULL_MODE_FRONT;
        case CullModeFlag::Back:
            return D3D12_CULL_MODE_BACK;
        default:
            RHI_LOG_ERROR(std::format(L"Unsupported RHI CullModeFlag, Mode = {}", toWString(cullModeFlag)),
                          RhiApi::DirectX12);
            return D3D12_CULL_MODE_NONE;
        }
    }

    BOOL toDirectX12(FrontFace frontFace)
    {
        switch (frontFace)
        {
        case FrontFace::CounterClockwise:
            return TRUE;
        case FrontFace::Clockwise:
            return FALSE;
        default:
            RHI_LOG_ERROR(std::format(L"Unsupported RHI FrontFace, Face = {}", toWString(frontFace)),
                          RhiApi::DirectX12);
            return FALSE;
        }
    }

    D3D12_RESOURCE_FLAGS textureFlagtoDirectX12(TextureFlags flags, Format format)
    {
        D3D12_RESOURCE_FLAGS dx12Flags = D3D12_RESOURCE_FLAG_NONE;

        const bool isDepth = isDepthFormat(format);

        if ((flags & TextureFlags::RenderTarget) != TextureFlags::None)
        {
            dx12Flags |= isDepth ? D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL : D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        }

        if ((flags & TextureFlags::UnorderedAccess) != TextureFlags::None ||
            (flags & TextureFlags::GenerateMipmaps) != TextureFlags::None)
        {
            if (isDepth)
            {
                RHI_LOG_ERROR(L"Depth textures cannot support unordered access", RhiApi::DirectX12);

                return D3D12_RESOURCE_FLAG_NONE;
            }

            dx12Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        }

        if (isDepth && (flags & TextureFlags::RenderTarget) != TextureFlags::None &&
            (flags & TextureFlags::ShaderResource) == TextureFlags::None)
        {
            dx12Flags |= D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE;
        }

        return dx12Flags;
    }

    D3D12_INPUT_CLASSIFICATION toDirectX12(VertexInputRate vertexInputRate)
    {
        switch (vertexInputRate)
        {
        case TiRHI::VertexInputRate::Vertex:
            return D3D12_INPUT_CLASSIFICATION::D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
        case TiRHI::VertexInputRate::Instance:
            return D3D12_INPUT_CLASSIFICATION::D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA;
        default:
            RHI_LOG_FATAL(
                std::format(L"Unsupported RHI VertexInputRate, VertexInputRate = {}", toWString(vertexInputRate)),
                RhiApi::DirectX12);
        }

        return {};
    }

    DXGI_FORMAT toDirectX12(IndexType type)
    {
        switch (type)
        {
        case IndexType::UInt16:
            return DXGI_FORMAT_R16_UINT;

        case IndexType::UInt32:
            return DXGI_FORMAT_R32_UINT;

        default:
            RHI_LOG_FATAL(std::format(L"Unsupported RHI IndexType, IndexType = {}", toWString(type)),
                          RhiApi::DirectX12);
            return DXGI_FORMAT_UNKNOWN;
        }

        return DXGI_FORMAT_UNKNOWN;
    }

    DXGI_FORMAT toDirectX12SRVFormat(Format format)

    {
        switch (format)
        {
        case Format::D16UNorm:
            return DXGI_FORMAT_R16_UNORM;

        case Format::D32Float:
            return DXGI_FORMAT_R32_FLOAT;

        case Format::D24UNormS8UInt:
            return DXGI_FORMAT_R24_UNORM_X8_TYPELESS;

        case Format::D32FloatS8UInt:
            return DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;

        default:
        {
            RHI_LOG_FATAL(std::format(L"Unsupported toDirectX12SRVFormat, format = {}", toWString(format)),
                          RhiApi::DirectX12);
            return DXGI_FORMAT_UNKNOWN;
        }
        }
        return DXGI_FORMAT_UNKNOWN;
    }

    D3D12_COMPARISON_FUNC toDirectX12(CompareOp compareOp)
    {
        switch (compareOp)
        {
        case TiRHI::CompareOp::Never:
            return D3D12_COMPARISON_FUNC_NEVER;

        case TiRHI::CompareOp::Less:
            return D3D12_COMPARISON_FUNC_LESS;

        case TiRHI::CompareOp::Equal:
            return D3D12_COMPARISON_FUNC_EQUAL;

        case TiRHI::CompareOp::LessOrEqual:
            return D3D12_COMPARISON_FUNC_LESS_EQUAL;

        case TiRHI::CompareOp::Greater:
            return D3D12_COMPARISON_FUNC_GREATER;

        case TiRHI::CompareOp::NotEqual:
            return D3D12_COMPARISON_FUNC_NOT_EQUAL;

        case TiRHI::CompareOp::GreaterOrEqual:
            return D3D12_COMPARISON_FUNC_GREATER_EQUAL;

        case TiRHI::CompareOp::Always:
            return D3D12_COMPARISON_FUNC_ALWAYS;

        default:
            RHI_LOG_FATAL(std::format(L"Unsupported CompareOp, CompareOp = {}", toWString(compareOp)),
                          RhiApi::DirectX12);

            return D3D12_COMPARISON_FUNC_NONE;
        }
    }

    D3D12_RECT toDirectX12(Rect2D rect)
    {
        const int64_t right = static_cast<int64_t>(rect.offset.x) + rect.extend.width;
        const int64_t bottom = static_cast<int64_t>(rect.offset.y) + rect.extend.height;
        if (right < std::numeric_limits<LONG>::min() || right > std::numeric_limits<LONG>::max() ||
            bottom < std::numeric_limits<LONG>::min() || bottom > std::numeric_limits<LONG>::max())
        {
            RHI_LOG_ERROR(L"Rect2D exceeds DirectX12 rectangle coordinate limits", RhiApi::DirectX12);
            return {};
        }

        return {static_cast<LONG>(rect.offset.x), static_cast<LONG>(rect.offset.y), static_cast<LONG>(right),
                static_cast<LONG>(bottom)};
    }

} // namespace TiRHI::DirectX12::Private
