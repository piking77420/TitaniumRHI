#include <DirectX12-CommandList.hpp>

#include <format>

#if defined(TITANIUM_USE_PIX)
#include <pix3.h>
#endif // defined(TITANIUM_USE_PIX)

#include <Titanium/Log.hpp>
#include <DirectX12/DirectX12-RHI.hpp>
#include <DirectX12/DirectX12-Device.hpp>
#include <DirectX12/DirectX12-RenderTargets.hpp>
#include <DirectX12/Private/RhiToDirectX12.hpp>
#include <DirectX12/DirectX12-GraphicPipeline.hpp>
#include <DirectX12/DirectX12-ComputePipeline.hpp>
#include <DirectX12/DirectX12-DescriptorSet.hpp>
#include <DirectX12/DirectX12-Sampler.hpp>
#include <DirectX12/DirectX12-Buffer.hpp>
#include <DirectX12/DirectX12-Texture.hpp>
#include <DirectX12/Private/MipMap.hpp>

static uint8_t toPixColor(float value)
{
    return static_cast<uint8_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f);
}

namespace TiRHI::DirectX12
{
    CommandList::CommandList(Device& device)
        : BaseCommandList(device)
    {
    }

    bool CommandList::build()
    {
        m_allocators.resize(getRHI().getFrameInFlight());

        for (uint32_t i = 0; i < m_allocators.size(); ++i)
        {
            auto& cmdAlloc = m_allocators[i];

            const HRESULT hrCmdAllocCreated = getDevice().getNativeDevice()->CreateCommandAllocator(
                D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&cmdAlloc));
            if (FAILED(hrCmdAllocCreated))
            {
                const std::wstring name =
                    std::format(L"CommandAlloc {} [{}]", (getName().empty() ? L"" : getNameW()), i);
                cmdAlloc->SetName(name.c_str());

                RHI_LOG_ERROR(
                    std::format(L"Create Command Allocator {} failed!\n Error Code: {}", name, hrCmdAllocCreated),
                    RhiApi::DirectX12);
                return false;
            }
            else
            {
                const std::wstring name =
                    std::format(L"CommandAlloc {} [{}]", (getName().empty() ? L"" : getNameW()), i);
                cmdAlloc->SetName(name.c_str());

                RHI_LOG_INFO(std::format(L"Create Command Allocator {} success! name : {}", i, name),
                             RhiApi::DirectX12);
            }
        }

        const HRESULT hrCmdListCreated = getDevice().getNativeDevice()->CreateCommandList(
            0, D3D12_COMMAND_LIST_TYPE_DIRECT, m_allocators[0].Get(), nullptr, IID_PPV_ARGS(&m_commandList));
        if (FAILED(hrCmdListCreated))
        {
            RHI_LOG_ERROR(std::format(L"Create Command List failed! {} failed! ", hrCmdListCreated), RhiApi::DirectX12);
            return false;
        }
        else
        {
            const std::wstring name = getNameW();
            m_commandList->SetName(name.c_str());
            RHI_LOG_INFO(std::format(L"Create Command List success.\nName : {}, Handle : {}", name,
                                     reinterpret_cast<void*>(m_commandList.Get())),
                         RhiApi::DirectX12);
        }

        m_commandList->Close();

        return m_timeStampManager.build();
    }

    bool CommandList::beginRecord()
    {
        if (!onBeginRecord())
            return false;

        const size_t currentFrame = getRHI().getCurrentFrame();

        const HRESULT hrAllocator = m_allocators[currentFrame]->Reset();

        if (FAILED(hrAllocator))
            return false;

        const HRESULT hrCommandList = m_commandList->Reset(m_allocators[currentFrame].Get(), nullptr);

        if (FAILED(hrCommandList))
            return false;

        m_timeStampManager.beginFrame();
        resetOnRecord();
        bindDescriptorHeaps();
        return true;
    }

    bool CommandList::endRecord()
    {
        m_timeStampManager.resolve();

        const HRESULT hr = m_commandList->Close();

        if (FAILED(hr))
        {
            RHI_LOG_ERROR(std::format(L"Close Command List failed: {}", hr), RhiApi::DirectX12);

            return false;
        }

        onEndRecord();

        return true;
    }

    void CommandList::beginDebugLabel(std::string_view name,
                                      [[maybe_unused]] std::optional<std::span<const float, 4>> color)
    {
        if (!getRHI().getUseDebugLabel())
            return;

#if defined(TITANIUM_USE_PIX)
        UINT64 colorPix = PIX_COLOR_DEFAULT;
        if (color)
        {
            const std::span<const float, 4> colors = *color;
            const auto toByte = [](float v) -> uint8_t
            { return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f); };

            colorPix = PIX_COLOR(toByte(colors[0]), toByte(colors[1]), toByte(colors[2]));
        }
        PIXBeginEvent(m_commandList.Get(), colorPix, name.data());
#endif
    }

    void CommandList::endDebugLabel()
    {
        if (!getRHI().getUseDebugLabel())
            return;

#if defined(TITANIUM_USE_PIX)
        PIXEndEvent(m_commandList.Get());
#endif // defined(TITANIUM_USE_PIX)
    }

    void CommandList::beginTimeStamp(std::string_view name)
    {
        m_timeStampManager.onNewTimeStamp(name);
    }

    void CommandList::endTimeStamp()
    {
        m_timeStampManager.onEndTimeStamp();
    }

    bool CommandList::beginRenderPass(const BeginRenderPass& beginRenderPass, RenderTargets& renderTargets)
    {
        if (!onBeginRenderPass(beginRenderPass, renderTargets))
            return false;

        const auto colorAtt = m_recordState.renderPassDescritptor->getColorAttachements();
        const auto depthAtt = m_recordState.renderPassDescritptor->getDepthAttachement();
        const auto renderTargetAttachement = renderTargets.getColorAttachements();
        const auto depthTargetAttachement = renderTargets.getDepthAttachement();

        const size_t colorCount = colorAtt.size();

        // Validate before modifying command-list state.
        if (colorCount > D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT)
            return false;
        std::array<D3D12_RENDER_PASS_RENDER_TARGET_DESC, D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT> desc{};

        auto fillRenderTargetDesc = [device = &getDevice()](D3D12_RENDER_PASS_RENDER_TARGET_DESC& desc,
                                                            const Texture& texture,
                                                            const AttachmentDescriptor& attachmentDescriptor)
        {
            const std::optional<TiRHI::DirectX12::Private::DescriptorHandle>& handle =
                Texture::Private::getRenderTargetViewHandle(texture);
            if (!handle)
            {
                RHI_LOG_ERROR(
                    std::format(L"Failed to get D3D12_CPU_DESCRIPTOR_HANDLE fo the texture {}", texture.getNameW()),
                    RhiApi::DirectX12);
                return;
            }

            desc.cpuDescriptor = handle->cpuHandle;
            desc.BeginningAccess.Type = Private::toDirectX12(attachmentDescriptor.loadOp);

            desc.BeginningAccess.Clear.ClearValue.Format = Private::toDirectX12(attachmentDescriptor.format);

            desc.EndingAccess.Type = D3D12_RENDER_PASS_ENDING_ACCESS_TYPE_PRESERVE;
        };

        for (size_t i = 0; i < colorCount; ++i)
        {
            if (!renderTargetAttachement[i])
                continue;

            fillRenderTargetDesc(desc[i], *renderTargetAttachement[i], colorAtt[i]);
            std::copy(beginRenderPass.clearColors[i].begin(), beginRenderPass.clearColors[i].end(),
                      desc[i].BeginningAccess.Clear.ClearValue.Color);
        }

        D3D12_RENDER_PASS_DEPTH_STENCIL_DESC depthDesc{};
        D3D12_RENDER_PASS_DEPTH_STENCIL_DESC* depthDescPtr = nullptr;

        if (depthAtt)
        {
            if (!depthTargetAttachement || !*depthTargetAttachement)
                return false;

            const Texture& depthTexture = **depthTargetAttachement;

            const auto& handle = Texture::Private::getRenderTargetViewHandle(depthTexture);

            if (!handle)
                return false;

            depthDesc.cpuDescriptor = handle->cpuHandle;

            depthDesc.DepthBeginningAccess.Type = Private::toDirectX12(depthAtt->loadOp);

            depthDesc.DepthEndingAccess.Type = Private::toDirectX12(depthAtt->storeOp);

            depthDesc.StencilBeginningAccess.Type = Private::toDirectX12(depthAtt->stencilLoadOp);

            depthDesc.StencilEndingAccess.Type = Private::toDirectX12(depthAtt->stencilStoreOp);

            const bool clearDepth = depthAtt->loadOp == LoadOp::Clear;

            const bool clearStencil = depthAtt->stencilLoadOp == LoadOp::Clear;

            if (clearDepth || clearStencil)
            {
                if (!beginRenderPass.clearDepthStencil)
                    return false;

                D3D12_CLEAR_VALUE clearValue{};

                clearValue.Format = Private::toDirectX12(depthAtt->format);

                clearValue.DepthStencil.Depth = beginRenderPass.clearDepthStencil->depth;

                clearValue.DepthStencil.Stencil = beginRenderPass.clearDepthStencil->stencil;

                if (clearDepth)
                {
                    depthDesc.DepthBeginningAccess.Clear.ClearValue = clearValue;
                }

                if (clearStencil)
                {
                    depthDesc.StencilBeginningAccess.Clear.ClearValue = clearValue;
                }
            }

            depthDescPtr = &depthDesc;
        }
        m_commandList->BeginRenderPass(static_cast<UINT>(colorCount), colorCount > 0 ? desc.data() : nullptr,
                                       depthDescPtr, D3D12_RENDER_PASS_FLAG_NONE);

        trackResource(renderTargets);
        return true;
    }

    void CommandList::endRenderPass()
    {
        assert(m_recordState.renderTargets);

        m_commandList->EndRenderPass();

        onEndRenderPass();
    }

    bool CommandList::beginRendering(const BeginRendering& beginRendering, RenderTargets& renderTarget)
    {
        if (!onBeginRendering(beginRendering, renderTarget))
            return false;

        std::array<D3D12_CPU_DESCRIPTOR_HANDLE, D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT> renderTargetrtvHandle;

        for (size_t i = 0; i < beginRendering.colorTargets.size(); i++)
        {
            Texture* texture = renderTarget.getColorAttachements()[i];
            if (!texture)
                return false;
            std::optional optHandle = Texture::Private::getRenderTargetViewHandle(*texture);
            if (!optHandle)
                return false;

            renderTargetrtvHandle[i] = optHandle->cpuHandle; // TODO offset per mip and layer
        }
        bool dsvOk = false;
        bool isClearDepth = false;
        std::optional depthAttachementOpt = renderTarget.getDepthAttachement();
        D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle{};
        if (depthAttachementOpt)
        {
            Texture* texture = *depthAttachementOpt;
            isClearDepth = beginRendering.depthTarget->loadOp == LoadOp::Clear;
            if (texture)
            {
                if (std::optional optHandle = Texture::Private::getRenderTargetViewHandle(*texture))
                {
                    dsvHandle = optHandle->cpuHandle;
                    dsvOk = true;
                }
            }
        }

        m_commandList->OMSetRenderTargets(static_cast<UINT>(beginRendering.colorTargets.size()),
                                          renderTargetrtvHandle.data(), FALSE, dsvOk ? &dsvHandle : nullptr);
        D3D12_RECT rect = Private::toDirectX12(beginRendering.renderArea);
        const bool clearWholeAttachment = rect.left == 0 && rect.top == 0 &&
                                          rect.right == static_cast<LONG>(renderTarget.getWidth()) &&
                                          rect.bottom == static_cast<LONG>(renderTarget.getHeight());
        const UINT clearRectCount = clearWholeAttachment ? 0 : 1;
        const D3D12_RECT* clearRects = clearWholeAttachment ? nullptr : &rect;
        for (size_t i = 0; i < beginRendering.colorTargets.size(); i++)
        {
            if (beginRendering.colorTargets[i].loadOp == LoadOp::Clear)
            {
                m_commandList->ClearRenderTargetView(renderTargetrtvHandle[i],
                                                     beginRendering.colorTargets[i].clearColor.data(), clearRectCount,
                                                     clearRects);
            }
        }

        if (dsvOk && isClearDepth)
        {
            m_commandList->ClearDepthStencilView(
                dsvHandle, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL,
                beginRendering.depthTarget->clearDepthStencil.depth,
                static_cast<UINT8>(beginRendering.depthTarget->clearDepthStencil.stencil), clearRectCount, clearRects);
        }

        trackResource(renderTarget);
        return true;
    }

    void CommandList::endRendering()
    {
        onEndRendering();
    }

    void CommandList::setViewPort(const Viewport& viewPort)
    {
        D3D12_VIEWPORT d3d12Viewport;
        d3d12Viewport.TopLeftX = viewPort.position.x;
        d3d12Viewport.TopLeftY = viewPort.position.y;
        d3d12Viewport.Width = viewPort.extend.width;
        d3d12Viewport.Height = viewPort.extend.height;
        d3d12Viewport.MinDepth = viewPort.minDepth;
        d3d12Viewport.MaxDepth = viewPort.maxDepth;
        m_commandList->RSSetViewports(1, &d3d12Viewport);
    }

    void CommandList::setScissors(const Rect2D& rect2d)
    {
        D3D12_RECT d3d12Scissors{};
        d3d12Scissors.left = rect2d.offset.x;
        d3d12Scissors.top = rect2d.offset.y;
        d3d12Scissors.right = rect2d.offset.x + static_cast<LONG>(rect2d.extend.width);
        d3d12Scissors.bottom = rect2d.offset.y + static_cast<LONG>(rect2d.extend.height);

        m_commandList->RSSetScissorRects(1, &d3d12Scissors);
    }

    void CommandList::transitionResource(Texture& texture, ResourceState state, const TextureSubresourceRange& range)
    {
        if (!texture.isValidRange(range))
            return;

        m_barriers.clear();

        const UINT baseMip = static_cast<UINT>(range.getBaseMipLevel());
        const UINT mipCount = range.getMipLevelCount() == TextureSubresourceRange::All
                                  ? static_cast<UINT>(texture.getLevel())
                                  : static_cast<UINT>(range.getMipLevelCount());
        const UINT baseLayer = static_cast<UINT>(range.getBaseArrayLayer());
        const UINT layerCount = range.getArrayLayerCount() == TextureSubresourceRange::All
                                    ? static_cast<UINT>(texture.getLayer())
                                    : static_cast<UINT>(range.getArrayLayerCount());
        const UINT basePlane = 0;
        const UINT planeCount = 1;

        const UINT totalMips = static_cast<UINT>(texture.getLevel());
        const UINT totalLayers = static_cast<UINT>(texture.getLayer());
        const bool wholeTexture = baseMip == 0 && mipCount == totalMips && baseLayer == 0 && layerCount == totalLayers;

        const auto uniformState = texture.getUniformState(range);
        const auto after = Private::toDirectX12(state);
        auto* resource = Texture::Private::getImage(texture);

        const auto appendBarrier = [&](D3D12_RESOURCE_STATES before, UINT subresource)
        {
            D3D12_RESOURCE_BARRIER barrier{};
            barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
            barrier.Transition.StateBefore = before;
            barrier.Transition.StateAfter = after;
            barrier.Transition.pResource = resource;
            barrier.Transition.Subresource = subresource;

            if (before == after)
            {
                // this is needed to make unorder acces visible
                if (before == D3D12_RESOURCE_STATES::D3D12_RESOURCE_STATE_UNORDERED_ACCESS)
                {
                    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
                    m_barriers.push_back(barrier);
                }
            }
            else
            {
                barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;

                m_barriers.push_back(barrier);
            }
        };

        if (wholeTexture && uniformState)
        {
            appendBarrier(Private::toDirectX12(*uniformState), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES);
        }
        else
        {
            constexpr UINT planeSlice = 0;
            // reserve for range
            m_barriers.reserve(static_cast<size_t>(mipCount) * static_cast<size_t>(layerCount));
            for (UINT layer = baseLayer; layer < baseLayer + layerCount; ++layer)
            {
                for (UINT mip = baseMip; mip < baseMip + mipCount; ++mip)
                {
                    const ResourceState before = uniformState ? *uniformState : texture.getState(mip, layer);

                    appendBarrier(Private::toDirectX12(before),
                                  calcSubresource(mip, layer, planeSlice, totalMips, totalLayers));
                }
            }
        }

        if (!m_barriers.empty())
        {
            m_commandList->ResourceBarrier(static_cast<UINT>(m_barriers.size()), m_barriers.data());
            trackResource(texture);
        }

        texture.setState(range, state);
    }

    void CommandList::transitionResource(Texture& texture, ResourceState state)
    {
        return transitionResource(texture, state, TextureSubresourceRange{});
    }

    void CommandList::transitionResource(Buffer& buffer, ResourceState state)
    {
        const ResourceState current = buffer.getState();
        const D3D12_RESOURCE_STATES stateBefore = Private::toDirectX12(current);
        const D3D12_RESOURCE_STATES stateAfter = Private::toDirectX12(state);
        ID3D12Resource* resource = buffer.getNativeBufferFrame();

        if (stateBefore == stateAfter) // Undle state uav uav as barrier
        {
            if (stateBefore == D3D12_RESOURCE_STATE_UNORDERED_ACCESS)
            {
                D3D12_RESOURCE_BARRIER barrier{};
                barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
                barrier.UAV.pResource = resource;
                m_commandList->ResourceBarrier(1, &barrier);
                trackResource(buffer);
            }

            buffer.setState(state);
            return;
        }

        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Transition.pResource = resource;
        barrier.Transition.StateBefore = stateBefore;
        barrier.Transition.StateAfter = stateAfter;
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;

        m_commandList->ResourceBarrier(1, &barrier);
        buffer.setState(state);
        trackResource(buffer);
    }

    void CommandList::bindPipeline(_GraphicPipeline& graphicPipeline)
    {
        BaseCommandList::bindPipeline(graphicPipeline);

        if (std::holds_alternative<std::monostate>(m_recordState.pipeline))
            return;

        const auto* root = GraphicPipeline::Private::getD3D12DescriptorRootSignatureLayout(graphicPipeline);
        if (!root)
            return;

        bindRootSignature(root ? root->rootSignature.Get() : nullptr);
        ID3D12PipelineState* state = GraphicPipeline::Private::getPipelineState(graphicPipeline);
        m_commandList->SetPipelineState(state);
        m_commandList->IASetPrimitiveTopology(DirectX12::Private::toDirectX12(graphicPipeline.getPrimitiveTopology()));
        trackResource(graphicPipeline);
    }

    void CommandList::bindPipeline(_ComputePipeline& computePipeline)
    {
        BaseCommandList::bindPipeline(computePipeline);

        if (std::holds_alternative<std::monostate>(m_recordState.pipeline))
            return;
        const auto* root = ComputePipeline::Private::getD3D12DescriptorRootSignatureLayout(computePipeline);
        if (!root)
            return;
        bindRootSignature(root ? root->rootSignature.Get() : nullptr);
        ID3D12PipelineState* state = ComputePipeline::Private::getPipelineState(computePipeline);
        m_commandList->SetPipelineState(state);
        trackResource(computePipeline);
    }

    void CommandList::bindDescriptorSet(const DescriptorSet& descriptorSet,
                                        [[maybe_unsed]] uint32_t set) // Fix multiple set
    {
        if (!BaseCommandList::onBindDescriptorSet(descriptorSet))
            return;

        const auto* root = getRootOfBindedPipeline();
        const bool isComputePipeline = std::holds_alternative<ComputePipeline*>(m_recordState.pipeline);

        if (!root)
            return;

        const auto& bindingsLayout = descriptorSet.getBindingsLayout();

        if (bindingsLayout.bindings.empty())
            return;

        // Preserves your existing lookup.
        // If spaceDescriptor stores multiple sets, select `set` here.
        const auto& spaceDescriptor = root->spaceDescriptor;
        (void)set;

        auto bindTable = [&](uint32_t rootParameterIndex, D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle)
        {
            if (isComputePipeline)
            {
                m_commandList->SetComputeRootDescriptorTable(rootParameterIndex, gpuHandle);
            }
            else
            {
                // Includes mesh and amplification shaders.
                m_commandList->SetGraphicsRootDescriptorTable(rootParameterIndex, gpuHandle);
            }
        };

        for (const auto& binding : bindingsLayout.bindings)
        {
            std::visit(
                [&](const auto& value)
                {
                    using T = std::remove_cvref_t<decltype(value)>;

                    if constexpr (std::is_same_v<T, DescriptorSet::SampledTexture>)
                    {
                        if (!value.texture || !value.sampler)
                            return;

                        const auto handleTexture = Texture::Private::getShaderRenderViewHandle(*value.texture);

                        const auto handleSampler = value.sampler->getShaderViewHandle();

                        if (!handleTexture || !handleSampler || handleTexture->gpuHandle.ptr == 0 ||
                            handleSampler->gpuHandle.ptr == 0)
                        {
                            return;
                        }

                        forEachShaderStage(value.shaderStageFlag,
                                           [&](ShaderStageFlags, uint32_t index)
                                           {
                                               const auto& offsetAndCount =
                                                   spaceDescriptor.bindingsSetTableOffset[index][value.bindingIndex];

                                               assert(offsetAndCount.count == 2);

                                               const auto& textureBinding =
                                                   spaceDescriptor.rootParameterTable[index][offsetAndCount.offset];

                                               const auto& samplerBinding =
                                                   spaceDescriptor.rootParameterTable[index][offsetAndCount.offset + 1];

                                               bindTable(textureBinding.rootParameterIndex, handleTexture->gpuHandle);

                                               bindTable(samplerBinding.rootParameterIndex, handleSampler->gpuHandle);
                                           });

                        trackResource(*value.texture);
                        trackResource(*value.sampler);
                    }
                    else if constexpr (std::is_same_v<T, DescriptorSet::UnorderedAccessTexture>)
                    {
                        if (!value.texture)
                            return;

                        const std::optional<TiRHI::DirectX12::Private::DescriptorHandle> handleTexture =
                            isComputePipeline ? Texture::Private::getUnorderedAccessView(*value.texture)
                                              : Texture::Private::getShaderRenderViewHandle(*value.texture);

                        if (!handleTexture || handleTexture->gpuHandle.ptr == 0)
                        {
                            return;
                        }

                        forEachShaderStage(value.shaderStageFlag,
                                           [&](ShaderStageFlags, uint32_t index)
                                           {
                                               const auto& offsetAndCount =
                                                   spaceDescriptor.bindingsSetTableOffset[index][value.bindingIndex];

                                               assert(offsetAndCount.count == 1);

                                               const auto& textureBinding =
                                                   spaceDescriptor.rootParameterTable[index][offsetAndCount.offset];

                                               bindTable(textureBinding.rootParameterIndex, handleTexture->gpuHandle);
                                           });

                        trackResource(*value.texture);
                    }
                    else if constexpr (std::is_same_v<T, DescriptorSet::ConstantBuffer> ||
                                       std::is_same_v<T, DescriptorSet::ReadOnlyBuffer> ||
                                       std::is_same_v<T, DescriptorSet::UnorderedAccessBuffer>)
                    {
                        if (!value.buffer)
                            return;

                        // ConstantBuffer requires a CBV.
                        // UnorderedAccessBuffer requires a UAV.
                        const auto* handleBuffer = value.buffer->getSRVHandleFrame();

                        if (!handleBuffer || handleBuffer->gpuHandle.ptr == 0)
                        {
                            return;
                        }

                        forEachShaderStage(value.shaderStageFlag,
                                           [&](ShaderStageFlags, uint32_t index)
                                           {
                                               const auto& offsetAndCount =
                                                   spaceDescriptor.bindingsSetTableOffset[index][value.bindingIndex];

                                               assert(offsetAndCount.count == 1);

                                               const auto& bufferBinding =
                                                   spaceDescriptor.rootParameterTable[index][offsetAndCount.offset];

                                               bindTable(bufferBinding.rootParameterIndex, handleBuffer->gpuHandle);
                                           });

                        trackResource(*value.buffer);
                    }
                    else
                    {
                        static_assert(AlwaysFalse<T>, "Unsupported binding type");
                    }
                },
                binding);
        }
    }

    void CommandList::bindVertexBuffer(uint32_t bindingIndex, uint64_t offset, Buffer& buffer)
    {
        if (!onBindBuffer())
        {
            return;
        }

        if (!std::holds_alternative<GraphicPipeline*>(m_recordState.pipeline))
            return;

        GraphicPipeline* pipeline = std::get<GraphicPipeline*>(m_recordState.pipeline);

        std::span<const uint32_t> stridesPerBinding = pipeline->getStridesPerBinding();

        if (stridesPerBinding.size() <= bindingIndex)
        {
            RHI_LOG_ERROR(std::format(L"Cannot bind vertex buffer at binding {}: graphics pipeline '{}' "
                                      L"has no valid vertex stride for this binding.",
                                      bindingIndex, pipeline->getNameW()),
                          _Derived::Api);
        }

        D3D12_VERTEX_BUFFER_VIEW view{};
        view.BufferLocation = buffer.getNativeBufferFrame()->GetGPUVirtualAddress() + offset;
        view.SizeInBytes = buffer.getSize();
        view.StrideInBytes = stridesPerBinding[bindingIndex];
        m_commandList->IASetVertexBuffers(bindingIndex, 1, &view);
        trackResource(buffer);
    }

    void CommandList::bindIndexBuffer(Buffer& buffer, uint64_t offset, IndexType format)
    {
        if (!buffer)
            return;

        if (!onBindBuffer())
        {
            return;
        }

        D3D12_INDEX_BUFFER_VIEW view{};
        view.BufferLocation = buffer.getNativeBufferFrame()->GetGPUVirtualAddress() + offset;
        view.SizeInBytes = buffer.getSize();
        view.Format = DirectX12::Private::toDirectX12(format);

        m_commandList->IASetIndexBuffer(&view);
        trackResource(buffer);
    }

    void CommandList::draw(uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance)
    {
        m_commandList->DrawInstanced(vertexCount, instanceCount, firstVertex, firstInstance);
    }

    void CommandList::drawIndirect(Buffer& buffer, uint64_t offset, uint32_t drawCount)
    {
        ID3D12CommandSignature* signature = Device::Private::getDrawIndirectSignatures(getDevice()).drawSignature.Get();
        if (!signature)
            return;
        if (drawCount == 0)
            return;
        m_commandList->ExecuteIndirect(signature, drawCount, buffer.getNativeBufferFrame(), 0ull, nullptr, 0ull);
    }

    void CommandList::drawIndexed(uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex,
                                  int32_t vertexOffset, uint32_t firstInstance)
    {
        m_commandList->DrawIndexedInstanced(indexCount, instanceCount, firstIndex, vertexOffset, firstInstance);
    }

    void CommandList::drawIndexedIndirect(Buffer& buffer, uint64_t offset, uint32_t drawCount)
    {
        ID3D12CommandSignature* signature =
            Device::Private::getDrawIndirectSignatures(getDevice()).drawIndexedSignature.Get();
        if (!signature)
            return;
        if (drawCount == 0)
            return;
        m_commandList->ExecuteIndirect(signature, drawCount, buffer.getNativeBufferFrame(), 0ull, nullptr, 0ull);
    }

    void CommandList::dispatchImpl(uint32_t x, uint32_t y, uint32_t z)
    {
        m_commandList->Dispatch(x, y, z);
    }

    void CommandList::pushConstant(void* data, size_t size)
    {
        if (data == nullptr || size == 0)
            return;

        if (std::holds_alternative<std::monostate>(m_recordState.pipeline))
            return;

        if (!m_recordStateD3D12.currentRootSignature)
            return;

        struct PipelinePushConstantInfo
        {
            DirectX12::Private::D3D12DescriptorRootSignatureLayout* ptrLayour = nullptr;
            const std::optional<PushConstant> pushConstant;
        };

        const PipelinePushConstantInfo pipelineInfo =
            std::visit(overloads{[](std::monostate) { return PipelinePushConstantInfo{}; },
                                 [&](const GraphicPipeline* pipeline)
                                 {
                                     if (!pipeline)
                                         return PipelinePushConstantInfo{};
                                     return PipelinePushConstantInfo{
                                         GraphicPipeline::Private::getD3D12DescriptorRootSignatureLayout(*pipeline),
                                         pipeline->getPushConstant()};
                                 },
                                 [&](const ComputePipeline* pipeline)
                                 {
                                     if (!pipeline)
                                         return PipelinePushConstantInfo{};
                                     return PipelinePushConstantInfo{
                                         ComputePipeline::Private::getD3D12DescriptorRootSignatureLayout(*pipeline),
                                         pipeline->getPushConstant()};
                                 }},
                       m_recordState.pipeline);

        if (pipelineInfo.ptrLayour && pipelineInfo.pushConstant)
        {
            // TODO use it above
            assert(size % 4 == 0);
            const UINT rootParameterIndex = pipelineInfo.ptrLayour->spaceDescriptor.pushConstantParameterIndex;
            m_commandList->SetGraphicsRoot32BitConstants(rootParameterIndex, static_cast<UINT>(size / 4), data, 0);
        }
    }

    void CommandList::upload2d(Texture& texture, std::span<const std::byte> data)
    {
        if (!m_commandList || !texture || data.empty())
            return;

        ID3D12Resource* dstResource = Texture::Private::getImage(texture);
        ID3D12Device* device = getDevice().getNativeDevice().Get();

        if (!dstResource)
            return;

        const D3D12_RESOURCE_DESC desc = dstResource->GetDesc();

        if (desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || desc.SampleDesc.Count != 1)
            return;

        D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
        UINT numRows = 0;
        UINT64 rowSize = 0;
        UINT64 uploadSize = 0;

        device->GetCopyableFootprints(&desc, 0, 1, 0, &footprint, &numRows, &rowSize, &uploadSize);

        if (numRows == 0 || rowSize == 0 || data.size_bytes() != rowSize * numRows)
            return;

        DirectX12::Private::StagingBuffer staging(getDevice(), uploadSize, m_lastSubmissionValue);

        if (!staging)
            return;

        std::byte* mapped = staging.mapData();

        if (!mapped)
            return;

        const auto* src = reinterpret_cast<const std::byte*>(data.data());

        // Copy CPU data directly into the aligned staging buffer.
        for (UINT row = 0; row < numRows; row++)
        {
            std::memcpy(mapped + footprint.Offset + static_cast<size_t>(row) * footprint.Footprint.RowPitch,
                        src + static_cast<size_t>(row) * rowSize, static_cast<size_t>(rowSize));
        }

        staging.unmapData();

        D3D12_TEXTURE_COPY_LOCATION source{};
        source.pResource = staging.getBuffer();
        source.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        source.PlacedFootprint = footprint;

        D3D12_TEXTURE_COPY_LOCATION destination{};
        destination.pResource = dstResource;
        destination.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        destination.SubresourceIndex = 0;

        m_commandList->CopyTextureRegion(&destination, 0, 0, 0, &source, nullptr);
        trackResource(std::move(staging));
    }

    void CommandList::generateMipmaps(Texture& texture, ResourceState stateAfterOp)
    {
        ID3D12GraphicsCommandList4* cmdList = m_commandList.Get();
        ID3D12Device* device = getDevice().getNativeDevice().Get();

        if (!device || !cmdList)
            return;

        std::span rhiResourceStates = texture.getStates();
        std::vector<D3D12_RESOURCE_STATES> resourceState;
        resourceState.reserve(rhiResourceStates.size());

        for (const auto& rhiResourceState : rhiResourceStates)
            resourceState.emplace_back(Private::toDirectX12(rhiResourceState));

        Device::Private::getMipMapGenerator(getDevice())
            .record(*device, *cmdList, texture, resourceState, Private::toDirectX12(stateAfterOp));

        texture.setState(stateAfterOp);
        trackResource(texture);
    }

    void CommandList::uploadBuffer(Buffer& buffer, uint64_t offset, std::span<const std::byte> data)
    {
        if (!m_commandList || !buffer || data.empty())
            return;

        ID3D12Device* nativeDevice = getDevice().getNativeDevice().Get();

        D3D12MA::Allocator& allocator = Device::Private::getAllocator(getDevice());

        ID3D12Resource* dst = buffer.getNativeBufferFrame();

        const uint64_t size = data.size_bytes();

        assert(size > 0);
        assert(offset <= dst->GetDesc().Width);
        assert(size <= dst->GetDesc().Width - offset);

        DirectX12::Private::StagingBuffer stagingBuffer(getDevice(), size, m_lastSubmissionValue);

        assert(SUCCEEDED(stagingBuffer.operator bool()));

        D3D12_RANGE readRange{0, 0};
        if (std::byte* ptr = stagingBuffer.mapData())
        {
            std::memcpy(ptr, data.data(), size);
            stagingBuffer.unmapData();
        }
        m_commandList->CopyBufferRegion(dst, offset, stagingBuffer.getBuffer(), 0, size);
        trackResource(std::move(stagingBuffer));
        trackResource(buffer);
    }

    void CommandList::resetOnRecord()
    {
        m_recordStateD3D12.reset();
    }

    void CommandList::bindDescriptorHeaps()
    {
        ID3D12DescriptorHeap* heaps[] = {Device::Private::getDescriptorAllocatorCbvSrvUav(getDevice()).getHeap().Get(),

                                         Device::Private::getDescriptorAllocatorSampler(getDevice()).getHeap().Get()};

        m_commandList->SetDescriptorHeaps(2, heaps);
    }

    void CommandList::bindRootSignature(ID3D12RootSignature* rootSignature)
    {
        if (m_recordStateD3D12.currentRootSignature == rootSignature)
            return;
        const bool isComputePipeline = std::holds_alternative<ComputePipeline*>(m_recordState.pipeline);

        if (isComputePipeline)
            m_commandList->SetComputeRootSignature(rootSignature);
        else
            m_commandList->SetGraphicsRootSignature(rootSignature);

        m_recordStateD3D12.currentRootSignature = rootSignature;
    }

    void CommandList::markResourceFrame(uint64_t submisionValue)
    {
        for (auto& res : m_trackedResource)
        {
            std::visit(
                [&submisionValue](auto&& re)
                {
                    if constexpr (std::is_same_v<std::remove_reference_t<decltype(re)>, Private::StagingBuffer>)
                    {
                        re.setLastFrameUsed(submisionValue);
                    }
                    else if constexpr (std::is_same_v<std::remove_reference_t<decltype(re)>,
                                                      std::pair<Buffer*, uint32_t>>)
                    {
                        auto& resourceAndFrameIndex = re;
                        if (resourceAndFrameIndex.first)
                            resourceAndFrameIndex.first->setLastFrameUsed(submisionValue, resourceAndFrameIndex.second);
                    }
                    else
                    {
                        if (re)
                            re->setLastFrameUsed(submisionValue);
                    }
                },
                res);
        }
        m_lastSubmissionValue = submisionValue;
        m_trackedResource.clear();
    }

    void CommandList::trackResource(Buffer& buffer)
    {
        m_trackedResource.emplace_back(std::in_place_type<std::pair<Buffer*, uint32_t>>, &buffer,
                                       buffer.getCurrentAllocatedFrameIndex());
    }

    void CommandList::trackResource(Sampler& sampler)
    {
        m_trackedResource.emplace_back(&sampler);
    }

    void CommandList::trackResource(Texture& texture)
    {
        m_trackedResource.emplace_back(&texture);
    }

    void CommandList::trackResource(GraphicPipeline& graphicPipeline)
    {
        m_trackedResource.emplace_back(&graphicPipeline);
    }

    void CommandList::trackResource(ComputePipeline& computePipeline)
    {
        m_trackedResource.emplace_back(&computePipeline);
    }

    void CommandList::trackResource(RenderTargets& renderTarget)
    {
        for (auto& texture : renderTarget.getColorAttachements())
        {
            if (texture)
                trackResource(*texture);
        }

        if (const std::optional<Texture*>& texture = renderTarget.getDepthAttachement())
        {
            if (texture)
                trackResource(**texture);
        }
    }

    void CommandList::trackResource(Private::StagingBuffer&& stagingBuffer)
    {
        m_trackedResource.emplace_back(std::move(stagingBuffer));
    }

    const DirectX12::Private::D3D12DescriptorRootSignatureLayout* CommandList::getRootOfBindedPipeline()
    {
        return std::visit(
            overloads{
                [](std::monostate) -> const DirectX12::Private::D3D12DescriptorRootSignatureLayout* { return nullptr; },
                [](const GraphicPipeline* pipeline) -> const DirectX12::Private::D3D12DescriptorRootSignatureLayout*
                {
                    if (!pipeline)
                        return nullptr;

                    return GraphicPipeline::Private::getD3D12DescriptorRootSignatureLayout(*pipeline);
                },
                [](const ComputePipeline* pipeline) -> const DirectX12::Private::D3D12DescriptorRootSignatureLayout*
                {
                    if (!pipeline)
                        return nullptr;

                    return ComputePipeline::Private::getD3D12DescriptorRootSignatureLayout(*pipeline);
                }},
            m_recordState.pipeline);
    }

} // namespace TiRHI::DirectX12
