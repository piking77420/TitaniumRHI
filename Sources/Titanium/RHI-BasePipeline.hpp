#ifndef TITANIUM_PIPELINE_H
#define TITANIUM_PIPELINE_H

#include <memory>
#include <span>
#include <ranges>
#include <optional>
#include <string>
#include <vector>

#include <Titanium/RHI-Object.hpp>
#include <Titanium/RHI-EnumToString.hpp>
#include <Titanium/RHITypes.hpp>
#include <Titanium/Log.hpp>

namespace TiRHI
{
    template<typename T, typename TDevice, typename TDescriptorSet>
    class BasePipeline : public Object<T, TDevice>
    {
    public:
        using DescriptorSet = TDescriptorSet;
        using BindingLayout = typename DescriptorSet::BaseDescriptorSet::BindingsLayout;
        using DescriptorSetLayoutEntry = typename DescriptorSet::BaseDescriptorSet::DescriptorSetLayoutEntry;

        BasePipeline() = delete;
        ~BasePipeline() = default;
        BasePipeline(const BasePipeline&) = delete;
        BasePipeline& operator=(const BasePipeline&) = delete;
        BasePipeline(BasePipeline&&) noexcept = default;
        BasePipeline& operator=(BasePipeline&&) noexcept = default;
        BasePipeline(TDevice& device)
            : Object<T, TDevice>(device)
        {
            static_assert(std::derived_from<T, BasePipeline<T, TDevice, TDescriptorSet>>);
        }

        BasePipeline& addModule(ShaderStage shaderStage, std::unique_ptr<uint8_t[]> data, uint32_t size,
                                std::string entryPoint)
        {
            m_binaryModule.emplace_back(BinaryModule{shaderStage, size, std::move(data), std::move(entryPoint)});
            return static_cast<T&>(*this);
        }

        BasePipeline& addModule(ShaderStage shaderStage, const std::span<const std::byte>& code, std::string entryPoint)
        {
            const uint32_t size = static_cast<uint32_t>(code.size());

            std::unique_ptr data = std::make_unique<uint8_t[]>(size);
            std::memcpy(data.get(), code.data(), size);
            m_binaryModule.emplace_back(BinaryModule{shaderStage, size, std::move(data), std::move(entryPoint)});
            return static_cast<T&>(*this);
        }

        T& setDescriptorSetLayoutEntries(const std::span<const DescriptorSetLayoutEntry>& descriptorSetLayoutEntries)
        {
            m_descriptorSetLayoutEntries.clear();
            m_descriptorSetLayoutEntries.reserve(descriptorSetLayoutEntries.size());
            for (const auto& layout : descriptorSetLayoutEntries)
            {
                m_descriptorSetLayoutEntries.emplace_back(layout);
            }

            return static_cast<T&>(*this);
        }

        std::span<const DescriptorSetLayoutEntry> getDescriptorSetLayoutEntries() const
        {
            return m_descriptorSetLayoutEntries;
        }

        T& setPushConstant(PushConstant pushConstant)
        {
            m_pushConstant.emplace(pushConstant);
            return static_cast<T&>(*this);
        }

        const std::optional<PushConstant>& getPushConstant() const
        {
            return m_pushConstant;
        }

        bool build()
        {
            if (!static_cast<T&>(*this).buildImpl())
                return false;

            clearModules();
            return true;
        }

    protected:
        void clearModules()
        {
            m_binaryModule.clear();
        }

        struct BinaryModule
        {
            ShaderStage stage;
            uint32_t size;
            std::unique_ptr<uint8_t[]> data;
            std::string entryPoint;
        };

        std::span<const BinaryModule> getModules()
        {
            return m_binaryModule;
        }

        bool getModule(const BinaryModule** const module, ShaderStage stage)
        {
            auto it = std::ranges::find_if(m_binaryModule,
                                           [&stage](const BinaryModule& binary) { return binary.stage == stage; });

            if (it == m_binaryModule.end())
            {
                *module = nullptr;
                return false;
            }

            *module = &(*it);
            return true;
        }

        std::optional<const BinaryModule*> getModule(ShaderStage stage)
        {
            const BinaryModule* module{nullptr};
            const bool success = getModule(&module, stage);

            return success ? std::optional<const BinaryModule*>(module) : std::optional<const BinaryModule*>{};
        }

        [[nodiscard]]
        uint32_t getMaxSetIndex() const
        {
            uint32_t maxIndex = 0;

            for (const auto& entry : m_descriptorSetLayoutEntries)
                maxIndex = std::max(maxIndex, entry.setIndex);

            return maxIndex;
        }

    private:
        std::vector<BinaryModule> m_binaryModule;

        std::vector<DescriptorSetLayoutEntry> m_descriptorSetLayoutEntries;

        std::optional<PushConstant> m_pushConstant;
    };

    template<typename T, typename TDevice, typename TDescriptorSet>
    class BaseComputePipeline : public BasePipeline<T, TDevice, TDescriptorSet>
    {
    public:
        using _Derived = T;
        using _DescriptorSet = TDescriptorSet;

        BaseComputePipeline() = delete;
        ~BaseComputePipeline() = default;
        BaseComputePipeline(const BaseComputePipeline&) = delete;
        BaseComputePipeline& operator=(const BaseComputePipeline&) = delete;
        BaseComputePipeline(BaseComputePipeline&&) noexcept = default;
        BaseComputePipeline& operator=(BaseComputePipeline&&) noexcept = default;
        BaseComputePipeline(TDevice& device)
            : BasePipeline<T, TDevice, TDescriptorSet>(device)
        {
            static_assert(std::derived_from<T, BaseComputePipeline<T, TDevice, TDescriptorSet>>);
        }
    };

    template<typename T, typename TDevice, typename TDescriptorSet, typename TRenderPassDescriptor,
             typename TRenderTarget>
    class BaseGraphicPipeline : public BasePipeline<T, TDevice, TDescriptorSet>
    {
    public:
        using _Derived = T;
        using _RenderPassDescriptor = TRenderPassDescriptor;
        using _RenderTarget = TRenderTarget;

        BaseGraphicPipeline() = delete;
        ~BaseGraphicPipeline() = default;
        BaseGraphicPipeline(const BaseGraphicPipeline&) = delete;
        BaseGraphicPipeline& operator=(const BaseGraphicPipeline&) = delete;
        BaseGraphicPipeline(BaseGraphicPipeline&&) noexcept = default;
        BaseGraphicPipeline& operator=(BaseGraphicPipeline&&) noexcept = default;
        BaseGraphicPipeline(TDevice& device)
            : BasePipeline<T, TDevice, TDescriptorSet>(device)
        {
            static_assert(std::derived_from<
                          T, BaseGraphicPipeline<T, TDevice, TDescriptorSet, TRenderPassDescriptor, TRenderTarget>>);
        }

        T& setRenderPassDescritptor(const _RenderPassDescriptor* renderPassDescriptor)
        {
            if (useDynamicRendering())
            {
                RHI_LOG_FATAL(L"Graphic Pipeline {}, device use dynamic rendering", _Derived::Api);
                return static_cast<T&>(*this);
            }

            m_renderPassVariant.emplace<const _RenderPassDescriptor*>(renderPassDescriptor);
            return static_cast<T&>(*this);
        }

        const _RenderPassDescriptor* getRenderPassDescriptor()
        {
            if (useDynamicRendering())
            {
                RHI_LOG_FATAL(L"Graphic Pipeline {}, device use dynamic rendering", _Derived::Api);
                return nullptr;
            }

            if (!std::holds_alternative<const _RenderPassDescriptor*>(m_renderPassVariant))
                return nullptr;

            return std::get<const _RenderPassDescriptor*>(m_renderPassVariant);
        }

        T& setRenderTarget(const _RenderTarget* renderTarget)
        {
            if (!useDynamicRendering() || std::holds_alternative<const _RenderPassDescriptor*>(m_renderPassVariant))
            {
                RHI_LOG_FATAL(L"Graphic Pipeline {}, device use dynamic rendering", _Derived::Api);
                return static_cast<T&>(*this);
            }

            m_renderPassVariant.emplace<const _RenderTarget*>(renderTarget);
            return static_cast<T&>(*this);
        }

        const _RenderTarget* getRenderTarget()
        {
            if (!useDynamicRendering())
            {
                RHI_LOG_FATAL(L"Graphic Pipeline {}, device use dynamic rendering", _Derived::Api);
                return nullptr;
            }

            if (!std::holds_alternative<const _RenderTarget*>(m_renderPassVariant))
                return nullptr;

            return std::get<const _RenderTarget*>(m_renderPassVariant);
        }

        T& setPrimitiveTopology(PrimitiveTopology primitiveTopology)
        {
            m_primitiveTopology = primitiveTopology;
            return static_cast<T&>(*this);
        }

        // TODO try to use dynamic state for vulkan
        PrimitiveTopology getPrimitiveTopology() const
        {
            return m_primitiveTopology;
        }

        T& setPolygoneMode(PolygonMode polygonMode)
        {
            m_polygonMode = polygonMode;
            return static_cast<T&>(*this);
        }

        PolygonMode getPolygoneMode() const
        {
            return m_polygonMode;
        }

        T& setCullModeFlag(CullModeFlag cullModeFlag)
        {
            m_cullModeFlag = cullModeFlag;
            return static_cast<T&>(*this);
        }

        CullModeFlag getCullFlagMode() const
        {
            return m_cullModeFlag;
        }

        T& setFrontFace(FrontFace cullModeFlag)
        {
            m_frontFace = cullModeFlag;
            return static_cast<T&>(*this);
        }

        FrontFace getFrontFace() const
        {
            return m_frontFace;
        }

        T& setVertexBindingDescription(std::span<const VertexBindingDescription> newVertexBindingDescriptions)
        {
            m_vertexBindingDescriptions.clear();
            m_vertexBindingDescriptions.assign(newVertexBindingDescriptions.begin(),
                                               newVertexBindingDescriptions.end());
            return static_cast<T&>(*this);
        }

        std::span<const VertexBindingDescription> getVertexBindingDescription() const
        {
            return m_vertexBindingDescriptions;
        }

        T& setVertexInputAttributeDescription(
            std::span<const VertexInputAttributeDescription> newVertexInputAttributeDescription)
        {
            m_vertexInputAttributeDescriptions.clear();
            m_vertexInputAttributeDescriptions.assign(newVertexInputAttributeDescription.begin(),
                                                      newVertexInputAttributeDescription.end());
            return static_cast<T&>(*this);
        }

        std::span<const VertexInputAttributeDescription> getVertexInputAttributeDescription() const
        {
            return m_vertexInputAttributeDescriptions;
        }

        bool getDepthTest() const
        {
            return m_depthTest;
        }

        T& setDepthTest(bool newDepthTest)
        {
            m_depthTest = newDepthTest;
            return static_cast<T&>(*this);
        }

        CompareOp getDepthCompareOp() const
        {
            return m_depthCompareOp;
        }

        T& setDepthCompareOp(CompareOp compareOp)
        {
            m_depthCompareOp = compareOp;
            return static_cast<T&>(*this);
        }

    protected:
        bool sanityCheck()
        {
            if (!useDynamicRendering() && !getRenderPassDescriptor())
            {
                RHI_LOG_ERROR(std::format(L"Graphics pipeline '{}': missing RenderPassDescriptor ", this->getNameW()),
                              _Derived::Api);
            }

            const auto bindings = getVertexBindingDescription();
            const auto attributes = getVertexInputAttributeDescription();

            if (bindings.empty() != attributes.empty())
            {
                RHI_LOG_ERROR(std::format(L"Graphics pipeline '{}': Invalid vertex input layout. "
                                          L"Vertex bindings and vertex attributes must both be defined "
                                          L"or both be empty (bindings: {}, attributes: {}).",
                                          this->getNameW(), bindings.size(), attributes.size()),
                              _Derived::Api);

                return false;
            }

            return true;
        }

    private:
        std::variant<std::monostate, const _RenderPassDescriptor*, const _RenderTarget*> m_renderPassVariant;

        PrimitiveTopology m_primitiveTopology = PrimitiveTopology::TriangleList;

        PolygonMode m_polygonMode = PolygonMode::Fill;

        CullModeFlag m_cullModeFlag = CullModeFlag::None;

        FrontFace m_frontFace = FrontFace::CounterClockwise;

        std::vector<VertexBindingDescription> m_vertexBindingDescriptions;

        std::vector<VertexInputAttributeDescription> m_vertexInputAttributeDescriptions;

        bool m_depthTest = false;

        CompareOp m_depthCompareOp = CompareOp::Never;

        bool useDynamicRendering() const
        {
            return this->getDevice().isUsing(AdapterFeatures::DynamicRendering);
        }
    };

} // namespace TiRHI

#endif // TITANIUM_PIPELINE_H
