#ifndef TITANIUM_COMMAND_LIST_H
#define TITANIUM_COMMAND_LIST_H

#include <format>
#include <optional>
#include <array>
#include <Titanium/RHI-Object.hpp>
#include <Titanium/Log.hpp>

namespace TiRHI
{
    struct ClearValueDepthStencil
    {
        float depth;
        uint32_t stencil;
    };

    struct ClearValueColor
    {
        std::array<float, 4> color;
    };

    struct BeginRenderPass
    {
        std::span<const ClearValueColor> clearColors;
        std::optional<ClearValueDepthStencil> clearDepthStencil;
        Rect2D renderArea;

        BeginRenderPass& setClearColors(std::span<const ClearValueColor> values) noexcept
        {
            clearColors = values;
            return *this;
        }

        BeginRenderPass& setClearDepthStencil(ClearValueDepthStencil value) noexcept
        {
            clearDepthStencil = value;
            return *this;
        }

        BeginRenderPass& setRenderArea(Rect2D area) noexcept
        {
            renderArea = area;
            return *this;
        }
    };

    template<typename T, typename TDevice, typename TRenderTarget, typename TRenderPassDescriptor,
             typename TGraphicPipeline, typename TComputePipeline, typename TDescriptorSet>
    class BaseCommandList : public Object<T, TDevice>
    {
    public:
        using _Derived = T;
        using _RenderPassDescriptor = TRenderPassDescriptor;
        using _RenderTarget = TRenderTarget;
        using _GraphicPipeline = TGraphicPipeline;
        using _ComputePipeline = TComputePipeline;
        using _DescriptorSet = TDescriptorSet;

        BaseCommandList() = delete;
        ~BaseCommandList() = default;
        BaseCommandList(const BaseCommandList&) = delete;
        BaseCommandList& operator=(const BaseCommandList&) = delete;
        BaseCommandList(BaseCommandList&&) noexcept = default;
        BaseCommandList& operator=(BaseCommandList&&) noexcept = default;
        BaseCommandList(TDevice& device)
            : Object<T, TDevice>(device)
        {
            static_assert(std::derived_from<T, BaseCommandList<T, TDevice, TRenderTarget, TRenderPassDescriptor,
                                                               TGraphicPipeline, TComputePipeline, TDescriptorSet>>);
        }

        void dispatch(uint32_t x, uint32_t y = 1, uint32_t z = 1)
        {
            if (!std::holds_alternative<TComputePipeline*>(m_recordState.pipeline))
            {
                RHI_LOG_ERROR(std::format(L"Command list :{}, Missing bindinded compute pipline while dispatch",
                                          this->getNameW()),
                              _Derived::Api);
                return;
            }

            if (x == 0)
                return;

            static_cast<_Derived*>(this)->dispatchImpl(x, y, z);
        }

    protected:
        using Pipeline = std::variant<std::monostate, _GraphicPipeline*, TComputePipeline*>;

        struct RecordState
        {
            bool isRecording = false;
            bool isInRenderPass = false;
            const _RenderPassDescriptor* renderPassDescritptor = nullptr;
            _RenderTarget* renderTargets = nullptr;
            Pipeline pipeline{};
            const _DescriptorSet* descriptorSet = nullptr;

            void reset()
            {
                isRecording = false;
                isInRenderPass = false;
                renderPassDescritptor = nullptr;
                renderTargets = nullptr;
                pipeline.emplace<std::monostate>();
                descriptorSet = nullptr;
            }
        } m_recordState;

        bool onBeginRecord()
        {
            if (m_recordState.isRecording)
            {
                RHI_LOG_ERROR(
                    std::format(
                        L"CommandList {}: Try to record commandList while the command list is already in record state",
                        this->getNameW()),
                    _Derived::Api);
                return false;
            }

            m_recordState.isRecording = true;

            return true;
        }

        void onEndRecord()
        {
            if (!m_recordState.isRecording)
            {

                RHI_LOG_ERROR(
                    std::format(L"CommandList {}: Try to ending record commandList while the command list was "
                                L"not in record state",
                                this->getNameW()),
                    _Derived::Api);
                return;
            }

            m_recordState.reset();
        }

        bool onBeginRendering()
        {
            if (!isInRecord())
                return false;

            const auto& feat = this->getDevice().getFeaturesEnable();
            if (std::ranges::find(feat, AdapterFeatures::DynamicRendering) == feat.end())
            {
                // TODO USE AN FLAG FOR FEATURS.....
                return false;
            }
            m_recordState.isInRenderPass = true;
            return true;
        }

        bool onBeginRenderPass(const BeginRenderPass& beginRenderPass, TRenderTarget& renderTargets)
        {
            if (!isInRecord())
                return false;

            if (!onRenderPassDescriptorValid(renderTargets))
            {
                return false;
            }

            if (!inspectRenderPassRenderTargetState())
            {
                m_recordState.renderTargets = nullptr;
                m_recordState.renderPassDescritptor = nullptr;
                return false;
            }
            m_recordState.isInRenderPass = true;
            return true;
        }

        void onEndRendering()
        {
            isInRecord();
            m_recordState.isInRenderPass = false;
        }

        void onEndRenderPass()
        {
            if (!isInRecord())
                return;

            if (!m_recordState.isInRenderPass)
            {
                RHI_LOG_ERROR(std::format(L"CommandList {}: Cannot end render pass: no render pass is currently active "
                                          L"on this command list.",
                                          this->getNameW()),
                              RhiApi::Common);
                return;
            }

            m_recordState.isInRenderPass = false;
            m_recordState.renderPassDescritptor = nullptr;
            m_recordState.renderTargets = nullptr;
        }

        bool inspectRenderPassRenderTargetState()
        {
            if (!m_recordState.renderTargets || !m_recordState.renderPassDescritptor)
                return false;

            const std::span colorAttachments = m_recordState.renderPassDescritptor->getColorAttachements();
            const std::optional depthAttachment = m_recordState.renderPassDescritptor->getDepthAttachement();

            const std::span colorTextures = m_recordState.renderTargets->getColorAttachements();
            const std::optional depthTextures = m_recordState.renderTargets->getDepthAttachement();
            const size_t attachmentCount = colorAttachments.size() + (depthAttachment.has_value() ? 1 : 0);

            if (colorAttachments.size() != colorTextures.size())
            {
                RHI_LOG_ERROR(
                    std::format(L"CommandList '{}': Color attachment count mismatch. "
                                L"RenderPassDescriptor expects {} attachments, but RenderTargets provides {}.",
                                this->getNameW(), colorAttachments.size(), colorTextures.size()),
                    RhiApi::Common);

                return false;
            }
            if (depthAttachment.has_value() != depthTextures.has_value())
            {
                RHI_LOG_ERROR(std::format(L"CommandList '{}': Depth attachment mismatch. "
                                          L"RenderPassDescriptor requires depth: {}, RenderTargets provides depth: {}.",
                                          this->getNameW(), depthAttachment.has_value(), depthTextures.has_value()),
                              RhiApi::Common);

                return false;
            }

            return true;
        }

        // THE RHI shoudln't make the transition automatically
        // it should be the responsability of user or his render graph
        /*
        void transitionRenderPassAttachments()
        {
            if (!m_recordState.renderTargets || !m_recordState.renderPassDescritptor)
                return;

            // TODO use the backen variant to batch the render state
            auto& commandList = static_cast<T&>(*this);
            auto& targets = *m_recordState.renderTargets;

            for (auto& texture : targets.getColorAttachements())
                static_cast<T&>(*this).transitionResource(*texture, ResourceState::RenderTarget);

            if (auto depthTexture = targets.getDepthAttachement())
            {
                assert(m_recordState.renderPassDescritptor->getDepthAttachement());
                const std::optional<AttachmentDescriptor>& attachement =
        m_recordState.renderPassDescritptor->getDepthAttachement(); if (attachement)
                {
                    const bool isReading = attachement->loadOp == LoadOp::LoadOp;
                    const bool isWritting = attachement->storeOp == StoreOp::Store;
                    const bool isReadOnly = isReading && !isWritting;
                    static_cast<T&>(*this).transitionResource(**depthTexture, isReadOnly ? ResourceState::DepthRead
                                                                                         : ResourceState::DepthWrite);
                }
            }
        }*/

        void bindPipeline(_GraphicPipeline& graphicPipeline)
        {
            m_recordState.pipeline.emplace<_GraphicPipeline*>(&graphicPipeline);
            m_recordState.descriptorSet = nullptr;
        }

        void bindPipeline(_ComputePipeline& computePipeline)
        {
            m_recordState.pipeline.emplace<_ComputePipeline*>(&computePipeline);
            m_recordState.descriptorSet = nullptr;
        }

        bool onBindDescriptorSet(const _DescriptorSet& _DescriptorSet)
        {
            if (std::holds_alternative<std::monostate>(m_recordState.pipeline))
            {
                RHI_LOG_ERROR(L"Try to bind descriptor set when no binded pipline", RhiApi::Common);
                return false;
            }

            m_recordState.descriptorSet = &_DescriptorSet;
            return true;
        }

        bool onBindBuffer()
        {
            if (std::holds_alternative<std::monostate>(m_recordState.pipeline))
            {
                RHI_LOG_ERROR(L"Cannot bind buffer: no pipeline is currently bound. "
                              L"Bind a pipeline before binding buffers.",
                              _Derived::Api);
                return false;
            }

            return true;
        }

    private:
        bool isInRecord() const
        {
            if (!m_recordState.isRecording)
            {
                RHI_LOG_ERROR(std::format(L"CommandList {}: Cannot begin render pass: command list was not recording.",
                                          this->getNameW()),
                              _Derived::Api);
                return false;
            }
        }

        bool onRenderPassDescriptorValid(TRenderTarget& renderTargets) 
        {
            if (!renderTargets.getRenderPassDescriptor())
            {
                RHI_LOG_ERROR(
                    std::format(
                        L"CommandList {}: Cannot begin render pass: RenderTargets{} 's render passDescritptor is null.",
                        this->getNameW(), renderTargets.getNameW()),
                    _Derived::Api);
                return false;
            }

            m_recordState.renderTargets = &renderTargets;
            m_recordState.renderPassDescritptor = renderTargets.getRenderPassDescriptor();
        }
    };

} // namespace TiRHI

#endif // TITANIUM_COMMAND_LIST_H
