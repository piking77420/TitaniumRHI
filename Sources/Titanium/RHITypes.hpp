#ifndef TITANIUM_RHI_TYPES_H
#define TITANIUM_RHI_TYPES_H

#include <Titanium/API.hpp>
#include <array>
#include <compare>
#include <functional>
#include <type_traits>
#include <variant>
#include <format>

#include <Titanium/RHI-EnumToString.hpp>
#include <Titanium/RHI-EnumFlag.hpp>

namespace TiRHI
{
    // helper for variant
    template<class... Ts>
    struct overloads : Ts...
    {
        using Ts::operator()...;
    };

    template<class T>
    inline constexpr bool AlwaysFalse = false;

    template<typename T, typename Variant>
    struct VariantIndex;

    template<typename T, typename... Ts>
    struct VariantIndex<T, std::variant<Ts...>>
    {
        static constexpr std::size_t value = []
        {
            constexpr bool matches[] = {std::is_same_v<T, Ts>...};

            for (std::size_t i = 0; i < sizeof...(Ts); ++i)
                if (matches[i])
                    return i;

            return sizeof...(Ts);
        }();

        static_assert(value < sizeof...(Ts), "Type not found in variant");
    };

    static constexpr uint32_t PushConstantSpace = 100;
    static constexpr uint32_t PushConstantRegister = 0;

    template<typename T, typename Variant>
    inline constexpr std::size_t VariantIndexV = VariantIndex<T, Variant>::value;

    enum struct RhiMessageSeverity
    {
        Verbose,
        Info,
        Warning,
        Error,
        Fatal
    };

    constexpr std::string_view toString(RhiMessageSeverity rhiMessageSeverity)
    {
        using namespace std::literals;

        switch (rhiMessageSeverity)
        {
        case RhiMessageSeverity::Verbose:
            return "Verbose"sv;
        case RhiMessageSeverity::Info:
            return "Info"sv;
        case RhiMessageSeverity::Warning:
            return "Warning"sv;
        case RhiMessageSeverity::Error:
            return "Error"sv;
        case RhiMessageSeverity::Fatal:
            return "Fatal"sv;
        }

        return "Unknown"sv;
    }

    constexpr std::wstring_view toWstring(RhiMessageSeverity rhiMessageSeverity)
    {
        using namespace std::literals;

        switch (rhiMessageSeverity)
        {
        case RhiMessageSeverity::Verbose:
            return L"Verbose"sv;
        case RhiMessageSeverity::Info:
            return L"Info"sv;
        case RhiMessageSeverity::Warning:
            return L"Warning"sv;
        case RhiMessageSeverity::Error:
            return L"Error"sv;
        case RhiMessageSeverity::Fatal:
            return L"Fatal"sv;
        }

        return L"Unknown"sv;
    }

#define RHI_API_LIST(X)                                                                                                \
    X(None)                                                                                                            \
    X(DirectX12)                                                                                                       \
    X(Metal)                                                                                                           \
    X(Vulkan)                                                                                                          \
    X(Common)

    enum struct RhiApi
    {
#define X(name) name,
        RHI_API_LIST(X)
#undef X
    };
    IMPLEMENT_TO_STRING_TITANIUM(RhiApi, RHI_API_LIST)

#define RHI_ADAPTER_FEATURES_LIST(X)                                                                                   \
    X(None)                                                                                                            \
    X(DrawIndirect)                                                                                                    \
    X(BindlessSet)                                                                                                     \
    X(DynamicRendering)                                                                                                \
    X(RayQuery)                                                                                                        \
    X(RayTracingPipeline)                                                                                              \
    X(MeshShader)

    enum struct AdapterFeatures : uint64_t
    {
#define X(name) name,
        RHI_ADAPTER_FEATURES_LIST(X)
#undef X
    };
    IMPLEMENT_TO_STRING_TITANIUM(AdapterFeatures, RHI_ADAPTER_FEATURES_LIST)

#define RHI_FORMAT_LIST(X)                                                                                             \
    X(R8UNorm)                                                                                                         \
    X(R8G8UNorm)                                                                                                       \
    X(R8G8B8A8UNorm)                                                                                                   \
    X(R8G8B8A8UNormSRGB)                                                                                               \
    X(B8G8R8A8UNorm)                                                                                                   \
    X(B8G8R8A8UNormSRGB)                                                                                               \
    X(R16Float)                                                                                                        \
    X(R16G16Float)                                                                                                     \
    X(R16G16B16A16Float)                                                                                               \
    X(R32Float)                                                                                                        \
    X(R32G32Float)                                                                                                     \
    X(R32G32B32Float)                                                                                                  \
    X(R32G32B32A32Float)                                                                                               \
    X(R32UInt)                                                                                                         \
    X(R32G32UInt)                                                                                                      \
    X(R32G32B32A32UInt)                                                                                                \
    X(D16UNorm)                                                                                                        \
    X(D24UNormS8UInt)                                                                                                  \
    X(D32Float)                                                                                                        \
    X(D32FloatS8UInt)

    enum struct Format
    {
#define X(name) name,
        RHI_FORMAT_LIST(X)
#undef X
    };

    constexpr bool isDepthFormat(Format format) noexcept
    {
        switch (format)
        {
        case Format::D16UNorm:
        case Format::D32Float:
        case Format::D24UNormS8UInt:
        case Format::D32FloatS8UInt:
            return true;

        default:
            return false;
        }
    }

    constexpr bool isStencilFormat(Format format) noexcept
    {
        switch (format)
        {
        case Format::D24UNormS8UInt:
        case Format::D32FloatS8UInt:
            return true;

        default:
            return false;
        }
    }

    TITANIUM_API uint32_t pixelSizeFromFormat(Format format);

#define RHI_SHADER_STAGE_LIST(X)                                                                                       \
    X(Vertex)                                                                                                          \
    X(Hull)                                                                                                            \
    X(Domain)                                                                                                          \
    X(Geometry)                                                                                                        \
    X(Pixel)                                                                                                           \
    X(Amplification)                                                                                                   \
    X(Mesh)                                                                                                            \
    X(Compute)                                                                                                         \
    X(RayGeneration)                                                                                                   \
    X(AnyHit)                                                                                                          \
    X(ClosestHit)                                                                                                      \
    X(Miss)                                                                                                            \
    X(Intersection)                                                                                                    \
    X(Callable)                                                                                                        \
    X(Count)

    enum struct ShaderStage : uint8_t
    {
#define X(name) name,
        RHI_SHADER_STAGE_LIST(X)
#undef X
    };

    IMPLEMENT_TO_STRING_TITANIUM(ShaderStage, RHI_SHADER_STAGE_LIST)

    IMPLEMENT_TO_STRING_TITANIUM(Format, RHI_FORMAT_LIST)

#define RHI_SHADER_STAGE_FLAG_LIST(X)                                                                                  \
    X(None, 0)                                                                                                         \
    X(Vertex, 1u << 0)                                                                                                 \
    X(Hull, 1u << 1)                                                                                                   \
    X(Domain, 1u << 2)                                                                                                 \
    X(Geometry, 1u << 3)                                                                                               \
    X(Pixel, 1u << 4)                                                                                                  \
    X(Compute, 1u << 5)                                                                                                \
    X(Amplification, 1u << 6)                                                                                          \
    X(Mesh, 1u << 7)                                                                                                   \
    X(RayGen, 1u << 8)                                                                                                 \
    X(AnyHit, 1u << 9)                                                                                                 \
    X(ClosestHit, 1u << 10)                                                                                            \
    X(Miss, 1u << 11)                                                                                                  \
    X(Intersection, 1u << 12)                                                                                          \
    X(Callable, 1u << 13)                                                                                              \
    X(AllGraphics, 0x000000DFu)                                                                                        \
    X(AllRayTracing, 0x00003F00u)                                                                                      \
    X(All, 0xFFFFFFFFu)

    enum struct ShaderStageFlags : uint32_t
    {
#define X(name, value) name = value,
        RHI_SHADER_STAGE_FLAG_LIST(X)
#undef X
    };

    template<typename F>
    inline void forEachShaderStage(ShaderStageFlags flags, F&& visitor)
    {
        uint32_t bits = static_cast<uint32_t>(flags);

        // Only individual shader-stage bits.
        constexpr uint32_t validMask = (1u << 14) - 1u;
        bits &= validMask;

        while (bits != 0)
        {
            const uint32_t bitIndex = std::countr_zero(bits);
            const uint32_t bit = 1u << bitIndex;

            visitor(static_cast<ShaderStageFlags>(bit), bitIndex);

            // Remove the lowest enabled bit.
            bits &= bits - 1;
        }
    }

    RHI_DEFINE_ENUM_FLAGS(ShaderStageFlags)
    IMPLEMENT_TO_STRING_FLAGS_TITANIUM(ShaderStageFlags, RHI_SHADER_STAGE_FLAG_LIST)

#define RHI_LOAD_OP_LIST(X)                                                                                            \
    X(LoadOp)                                                                                                          \
    X(Clear)                                                                                                           \
    X(DontCare)

    enum struct LoadOp
    {
#define X(name) name,
        RHI_LOAD_OP_LIST(X)
#undef X
    };
    IMPLEMENT_TO_STRING_TITANIUM(LoadOp, RHI_LOAD_OP_LIST)

#define RHI_STORE_OP_LIST(X)                                                                                           \
    X(Store)                                                                                                           \
    X(DontCare)                                                                                                        \
    X(None)

    enum struct StoreOp
    {
#define X(name) name,
        RHI_STORE_OP_LIST(X)
#undef X
    };

    IMPLEMENT_TO_STRING_TITANIUM(StoreOp, RHI_STORE_OP_LIST)

#define RHI_SAMPLE_COUNT_LIST(X)                                                                                       \
    X(Count1)                                                                                                          \
    X(Count2)                                                                                                          \
    X(Count4)                                                                                                          \
    X(Count8)                                                                                                          \
    X(Count16)                                                                                                         \
    X(Count32)                                                                                                         \
    X(Count64)

    enum struct SampleCount
    {
#define X(name) name,
        RHI_SAMPLE_COUNT_LIST(X)
#undef X
    };

    IMPLEMENT_TO_STRING_TITANIUM(SampleCount, RHI_SAMPLE_COUNT_LIST)

#define RHI_RESOURCE_STATE_LIST(X)                                                                                     \
    X(Undefined)                                                                                                       \
    X(Common)                                                                                                          \
    X(VertexBuffer)                                                                                                    \
    X(IndexBuffer)                                                                                                     \
    X(ConstantBuffer)                                                                                                  \
    X(ShaderResource)                                                                                                  \
    X(UnorderedAccess)                                                                                                 \
    X(RenderTarget)                                                                                                    \
    X(DepthWrite)                                                                                                      \
    X(DepthRead)                                                                                                       \
    X(CopySource)                                                                                                      \
    X(CopyDestination)                                                                                                 \
    X(IndirectArgument)                                                                                                \
    X(Present)                                                                                                         \
    X(Count)

    enum struct ResourceState // TODO include pixel shader resource
    {
#define X(name) name,
        RHI_RESOURCE_STATE_LIST(X)
#undef X
    };

    struct TextureSubresourceRange
    {
        static constexpr uint32_t All = UINT32_MAX;

        [[nodiscard]] constexpr uint32_t getBaseMipLevel() const noexcept
        {
            return m_baseMipLevel;
        }

        [[nodiscard]] constexpr uint32_t getMipLevelCount() const noexcept
        {
            return m_mipLevelCount;
        }

        [[nodiscard]] constexpr uint32_t getBaseArrayLayer() const noexcept
        {
            return m_baseArrayLayer;
        }

        [[nodiscard]] constexpr uint32_t getArrayLayerCount() const noexcept
        {
            return m_arrayLayerCount;
        }

        constexpr TextureSubresourceRange& setBaseMipLevel(uint32_t value) noexcept
        {
            m_baseMipLevel = value;
            return *this;
        }

        constexpr TextureSubresourceRange& setMipLevelCount(uint32_t value) noexcept
        {
            m_mipLevelCount = value;
            return *this;
        }

        constexpr TextureSubresourceRange& setBaseArrayLayer(uint32_t value) noexcept
        {
            m_baseArrayLayer = value;
            return *this;
        }

        constexpr TextureSubresourceRange& setArrayLayerCount(uint32_t value) noexcept
        {
            m_arrayLayerCount = value;
            return *this;
        }

    private:
        uint32_t m_baseMipLevel = 0;
        uint32_t m_mipLevelCount = All;

        uint32_t m_baseArrayLayer = 0;
        uint32_t m_arrayLayerCount = All;
    };

    [[nodiscard]] constexpr bool isWriteState(ResourceState state)
    {
        switch (state)
        {
        case ResourceState::Common:
        case ResourceState::UnorderedAccess:
        case ResourceState::RenderTarget:
        case ResourceState::DepthWrite:
        case ResourceState::CopyDestination:
            return true;

        default:
            return false;
        }
    }

    constexpr size_t ResourceStateCount = static_cast<size_t>(ResourceState::Count);

    static constexpr size_t getResourceCombinaisonIndex(ResourceState from, ResourceState to)
    {
        return static_cast<size_t>(from) * ResourceStateCount + static_cast<size_t>(to);
    }

    IMPLEMENT_TO_STRING_TITANIUM(ResourceState, RHI_RESOURCE_STATE_LIST)

#define RHI_PIPELINE_TYPE_LIST(X)                                                                                      \
    X(Graphics)                                                                                                        \
    X(Compute)                                                                                                         \
    X(RayTracing)

    enum struct PipelineType
    {
#define X(name) name,
        RHI_PIPELINE_TYPE_LIST(X)
#undef X
    };
    IMPLEMENT_TO_STRING_TITANIUM(PipelineType, RHI_PIPELINE_TYPE_LIST)

    template<typename T>
    requires(std::is_fundamental_v<T>)
    struct Extend2D
    {
        T width;
        T height;

        T& setWidth(T newWidth) noexcept
        {
            width = newWidth;
            return *this;
        }

        T& setHeight(T newHeight) noexcept
        {
            height = newHeight;
            return *this;
        }

        template<typename U>
        explicit operator Extend2D<U>() const noexcept
        {
            return {.width = static_cast<U>(width), .height = static_cast<U>(height)};
        }
    };

    using Extend2DF = Extend2D<float>;
    using Extend2DUi = Extend2D<uint32_t>;
    using Extend2DI = Extend2D<int32_t>;

    template<typename T>
    requires(std::is_fundamental_v<T>)
    struct OffSet2D
    {
        T x;
        T y;

        T& setX(T newX) noexcept
        {
            x = newX;
            return *this;
        }

        T& setHeight(T newY) noexcept
        {
            y = newY;
            return *this;
        }

        template<typename U>
        explicit operator OffSet2D<U>() const noexcept
        {
            return {.x = static_cast<U>(x), .y = static_cast<U>(y)};
        }
    };

    using Offset2DF = OffSet2D<float>;
    using Offset2DUi = OffSet2D<uint32_t>;
    using Offset2DI = OffSet2D<int32_t>;

    struct Viewport
    {
        Offset2DF position;
        Extend2DF extend;
        float minDepth = 0.0;
        float maxDepth = 1.0;

        Viewport& setPosition(Offset2DF newOffset2DF) noexcept
        {
            position = newOffset2DF;
            return *this;
        }

        Viewport& setExtend(Extend2DF newExtend2DF) noexcept
        {
            extend = newExtend2DF;
            return *this;
        }

        Viewport& setMinDepth(float newMinDepth) noexcept
        {
            minDepth = newMinDepth;
            return *this;
        }

        Viewport& setMaxDepth(float newMaxDepth) noexcept
        {
            maxDepth = newMaxDepth;
            return *this;
        }
    };

    struct Rect2D
    {
        Offset2DI offset;
        Extend2DUi extend;

        Rect2D& setOffset(Offset2DI newOffset) noexcept
        {
            offset = newOffset;
            return *this;
        }

        Rect2D& setExtend(Extend2DUi newExtend) noexcept
        {
            extend = newExtend;
            return *this;
        }
    };

    struct AttachmentDescriptor
    {
        Format format = {};
        SampleCount sampleCount = SampleCount::Count1;

        LoadOp loadOp = LoadOp::DontCare;
        StoreOp storeOp = StoreOp::DontCare;

        LoadOp stencilLoadOp = LoadOp::DontCare;
        StoreOp stencilStoreOp = StoreOp::DontCare;

        constexpr AttachmentDescriptor() = default;

        constexpr AttachmentDescriptor& setFormat(Format value) noexcept
        {
            format = value;
            return *this;
        }

        constexpr AttachmentDescriptor& setSampleCount(SampleCount value) noexcept
        {
            sampleCount = value;
            return *this;
        }

        constexpr AttachmentDescriptor& setLoadOp(LoadOp value) noexcept
        {
            loadOp = value;
            return *this;
        }

        constexpr AttachmentDescriptor& setStoreOp(StoreOp value) noexcept
        {
            storeOp = value;
            return *this;
        }

        constexpr AttachmentDescriptor& setStencilLoadOp(LoadOp value) noexcept
        {
            stencilLoadOp = value;
            return *this;
        }
    };

#define RHI_PRIMITIVE_TOPOLOGY_LIST(X)                                                                                 \
    X(PointList)                                                                                                       \
    X(LineList)                                                                                                        \
    X(LineStrip)                                                                                                       \
    X(TriangleList)                                                                                                    \
    X(TriangleStrip)                                                                                                   \
    X(LineListAdjacency)                                                                                               \
    X(LineStripAdjacency)                                                                                              \
    X(TriangleListAdjacency)                                                                                           \
    X(TriangleStripAdjacency)                                                                                          \
    X(PatchList)

    enum struct PrimitiveTopology : uint8_t
    {
#define X(name) name,
        RHI_PRIMITIVE_TOPOLOGY_LIST(X)
#undef X
    };

    IMPLEMENT_TO_STRING_TITANIUM(PrimitiveTopology, RHI_PRIMITIVE_TOPOLOGY_LIST)

#define RHI_POLYGON_MODE_LIST(X)                                                                                       \
    X(Fill)                                                                                                            \
    X(Line)                                                                                                            \
    X(Point)

    enum struct PolygonMode : uint8_t
    {
#define X(name) name,
        RHI_POLYGON_MODE_LIST(X)
#undef X
    };
    IMPLEMENT_TO_STRING_TITANIUM(PolygonMode, RHI_POLYGON_MODE_LIST)

#define RHI_CULL_MODE_FLAG_LIST(X)                                                                                     \
    X(None, 0)                                                                                                         \
    X(Front, 1u << 0)                                                                                                  \
    X(Back, 1u << 1)                                                                                                   \
    X(FrontAndBack, 1u << 3)

    enum struct CullModeFlag : uint8_t
    {
#define X(name, value) name = value,
        RHI_CULL_MODE_FLAG_LIST(X)
#undef X
    };

    RHI_DEFINE_ENUM_FLAGS(CullModeFlag)
    IMPLEMENT_TO_STRING_FLAGS_TITANIUM(CullModeFlag, RHI_CULL_MODE_FLAG_LIST)

#define RHI_FRONT_FACE_LIST(X)                                                                                         \
    X(CounterClockwise)                                                                                                \
    X(Clockwise)

    enum struct FrontFace : uint8_t
    {
#define X(name) name,
        RHI_FRONT_FACE_LIST(X)
#undef X
    };

    IMPLEMENT_TO_STRING_TITANIUM(FrontFace, RHI_FRONT_FACE_LIST)

#define RHI_FILTER_LIST(X)                                                                                             \
    X(Nearest)                                                                                                         \
    X(Linear)

    enum class Filter
    {
#define X(name) name,
        RHI_FILTER_LIST(X)
#undef X
    };

    IMPLEMENT_TO_STRING_TITANIUM(Filter, RHI_FILTER_LIST)

#define RHI_SAMPLER_ADDRESS_MODE_LIST(X)                                                                               \
    X(Repeat)                                                                                                          \
    X(MirroredRepeat)                                                                                                  \
    X(ClampToEdge)                                                                                                     \
    X(ClampToBorder)                                                                                                   \
    X(MirrorClampToEdge)

    enum class SamplerAddressMode
    {
#define X(name) name,
        RHI_SAMPLER_ADDRESS_MODE_LIST(X)
#undef X
    };

    IMPLEMENT_TO_STRING_TITANIUM(SamplerAddressMode, RHI_SAMPLER_ADDRESS_MODE_LIST)

    constexpr float LodClampNone = 1000.f;

#define RHI_COMPARE_OP_LIST(X)                                                                                         \
    X(Never)                                                                                                           \
    X(Less)                                                                                                            \
    X(Equal)                                                                                                           \
    X(LessOrEqual)                                                                                                     \
    X(Greater)                                                                                                         \
    X(NotEqual)                                                                                                        \
    X(GreaterOrEqual)                                                                                                  \
    X(Always)

    enum class CompareOp
    {
#define X(name) name,
        RHI_COMPARE_OP_LIST(X)
#undef X
    };

    IMPLEMENT_TO_STRING_TITANIUM(CompareOp, RHI_COMPARE_OP_LIST)

#define RHI_TEXTURE_FLAG_LIST(X)                                                                                       \
    X(None, 0)                                                                                                         \
    X(ShaderResource, 1u << 0)                                                                                         \
    X(RenderTarget, 1u << 1)                                                                                           \
    X(UnorderedAccess, 1u << 3)                                                                                        \
    X(CopySource, 1u << 4)                                                                                             \
    X(CopyDestination, 1u << 5)                                                                                        \
    X(GenerateMipmaps, 1u << 6)

    enum struct TextureFlags : uint32_t
    {
#define X(name, value) name = value,
        RHI_TEXTURE_FLAG_LIST(X)
#undef X
    };

    RHI_DEFINE_ENUM_FLAGS(TextureFlags)
    IMPLEMENT_TO_STRING_FLAGS_TITANIUM(TextureFlags, RHI_TEXTURE_FLAG_LIST)

#define RHI_DESCRIPTOR_TEXTURE_TYPE_LIST(X)                                                                            \
    X(Texture2D)                                                                                                       \
    X(Texture3D)

    enum struct TextureType : uint8_t
    {
#define X(name) name,
        RHI_DESCRIPTOR_TEXTURE_TYPE_LIST(X)
#undef X
    };

    IMPLEMENT_TO_STRING_TITANIUM(TextureType, RHI_DESCRIPTOR_TEXTURE_TYPE_LIST)

#define RHI_BUFFER_USAGE_FLAG_LIST(X)                                                                                  \
    X(None, 0)                                                                                                         \
    X(Vertex, 1u << 0)                                                                                                 \
    X(Index, 1u << 1)                                                                                                  \
    X(Constant, 1u << 2)                                                                                               \
    X(Structured, 1u << 3)                                                                                             \
    X(Raw, 1u << 4)                                                                                                    \
    X(Indirect, 1u << 5)                                                                                               \
    X(CopySource, 1u << 6)                                                                                             \
    X(CopyDestination, 1u << 7)                                                                                        \
    X(UnorderedAccess, 1u << 8)

    enum struct BufferUsage : uint16_t
    {
#define X(name, value) name = value,
        RHI_BUFFER_USAGE_FLAG_LIST(X)
#undef X
    };

    RHI_DEFINE_ENUM_FLAGS(BufferUsage)
    IMPLEMENT_TO_STRING_FLAGS_TITANIUM(BufferUsage, RHI_BUFFER_USAGE_FLAG_LIST)

#define RHI_BUFFER_MEMORY_LIST(X) \
    X(DeviceLocal) \
    X(HostVisible)

    enum struct BufferMemory : uint8_t
    {
#define X(name) name,
        RHI_BUFFER_MEMORY_LIST(X)
#undef X
    };

    IMPLEMENT_TO_STRING_TITANIUM(BufferMemory, RHI_BUFFER_MEMORY_LIST)

#define RHI_BUFFER_FRAME_MODE_LIST(X) \
    X(Single) \
    X(PerFrame)

    enum struct BufferFrameMode : uint8_t
    {
#define X(name) name,
        RHI_BUFFER_FRAME_MODE_LIST(X)
#undef X
    };

    IMPLEMENT_TO_STRING_TITANIUM(BufferFrameMode, RHI_BUFFER_FRAME_MODE_LIST)

    struct TimeStamp
    {
        std::string name;
        uint64_t start;
        uint64_t end;
        uint64_t elapsed;
        float timeInNanoSecond;
    };

    struct PushConstant
    {
        ShaderStageFlags flag;
        uint32_t size;
    };

    struct float2
    {
        std::array<float, 2> data;
    };

    struct float3
    {
        std::array<float, 3> data;
    };

    struct float4
    {
        std::array<float, 4> data;
    };

#define RHI_VERTEX_INPUT_RATE(X)                                                                                       \
    X(Vertex)                                                                                                          \
    X(Instance)

    enum struct VertexInputRate : uint8_t
    {
#define X(name) name,
        RHI_VERTEX_INPUT_RATE(X)
#undef X
    };
    IMPLEMENT_TO_STRING_TITANIUM(VertexInputRate, RHI_VERTEX_INPUT_RATE)

    struct VertexBindingDescription
    {
        uint32_t binding = 0;
        uint32_t stride = 0;
        VertexInputRate vertexInputRate = VertexInputRate::Vertex;

        auto operator<=>(const VertexBindingDescription&) const = default;
    };

    struct VertexInputAttributeDescription
    {
        uint32_t binding = 0;
        uint32_t location = 0;
        Format format{};
        uint32_t offset = 0;

        auto operator<=>(const VertexInputAttributeDescription&) const = default;
    };

#define RHI_INDEX_TYPE_LIST(X)                                                                                         \
    X(UInt16)                                                                                                          \
    X(UInt32)

    enum struct IndexType : uint8_t
    {
#define X(name) name,
        RHI_INDEX_TYPE_LIST(X)
#undef X
    };
    IMPLEMENT_TO_STRING_TITANIUM(IndexType, RHI_INDEX_TYPE_LIST)

#define RHI_DESCRIPTOR_SET_TYPE_LIST(X)                                                                                \
    X(Traditional)                                                                                                     \
    X(Bindless)

    enum struct DescriptorSetType : uint8_t
    {
#define X(name) name,
        RHI_DESCRIPTOR_SET_TYPE_LIST(X)
#undef X
    };
    IMPLEMENT_TO_STRING_TITANIUM(DescriptorSetType, RHI_DESCRIPTOR_SET_TYPE_LIST)

    using LogCallBackSignature = void (*)(const std::wstring&, RhiApi, RhiMessageSeverity);

    static constexpr uint64_t WholeSize = std::numeric_limits<uint64_t>::max();

    struct BufferRange
    {
        uint64_t offset = 0;
        uint64_t range = WholeSize;

        auto operator<=>(const BufferRange&) const = default;
    };

    // Indexed draw
    struct DrawIndexedIndirectCommand
    {
        uint32_t indexCount;
        uint32_t instanceCount;
        uint32_t firstIndex;
        int32_t vertexOffset;
        uint32_t firstInstance;
    };
    static_assert(sizeof(DrawIndexedIndirectCommand) == 20);

    // Non-indexed draw
    struct DrawIndirectCommand
    {
        uint32_t vertexCount;
        uint32_t instanceCount;
        uint32_t firstVertex;
        uint32_t firstInstance;
    };
    static_assert(sizeof(DrawIndirectCommand) == 16);

    // Compute dispatch
    struct DispatchIndirectCommand
    {
        uint32_t groupCountX;
        uint32_t groupCountY;
        uint32_t groupCountZ;
    };
    static_assert(sizeof(DispatchIndirectCommand) == 12);

    // Mesh shader dispatch
    struct DrawMeshTasksIndirectCommand
    {
        uint32_t groupCountX;
        uint32_t groupCountY;
        uint32_t groupCountZ;
    };
    static_assert(sizeof(DrawMeshTasksIndirectCommand) == 12);

    struct RhiCreate
    {
        LogCallBackSignature logCallback;
        size_t frameInFlight = 2;
        bool useDebugLabel = false;
        bool useTimeStamp = false;
    };

    using WindowHandle = void*;

    template<class T>
    inline void hashCombine(std::uint32_t& s, const T& v)
    {
        std::hash<T> h;
        s ^= h(v) + 0x9e3779b9 + (s << 6) + (s >> 2);
    }

    constexpr uint32_t alignUp(uint32_t size, uint32_t alignment)
    {
        const auto remainder = size % alignment;
        return remainder ? size + (alignment - remainder) : size;
    }

    constexpr uint64_t alignUp(uint64_t size, uint64_t alignment)
    {
        const auto remainder = size % alignment;
        return remainder ? size + (alignment - remainder) : size;
    }

    constexpr size_t MaxFramesInFlight = 3;
    static constexpr uint32_t MaxTimeStampQueryCount = 1024;
} // namespace TiRHI

#endif // TITANIUM_RHI_TYPES_H
