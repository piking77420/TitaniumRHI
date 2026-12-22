#ifndef TITANIUM_DIRECTX12_COMMAND_LIST_H
#define TITANIUM_DIRECTX12_COMMAND_LIST_H

#include <Titanium/API.hpp>
#include <vector>
#include <optional>
#include <variant>
#include <Titanium/RHI-SpecialMembers.hpp>
#include <Titanium/RHI-BaseCommandList.hpp>
#include <DirectX12/DirectX12-Header.hpp>
#include <DirectX12/Private/TimeStampManager.hpp>
#include <d3d12.h>
#include <Private/StaginBuffer.hpp>

namespace TiRHI::DirectX12
{
    namespace Private
    {
        struct D3D12DescriptorRootSignatureLayout;
    } // namespace Private

    class RHI;
    class Device;
    class RenderTargets;
    class Texture;
    class Buffer;
    class Sampler;
    class RenderPassDescriptor;
    class GraphicPipeline;
    class ComputePipeline;
    class DescriptorSet;
    class Texture;
    class Buffer;

    class TITANIUM_API CommandList
        : public BaseCommandList<CommandList, Device, RenderTargets, RenderPassDescriptor, GraphicPipeline,
                                 ComputePipeline, DescriptorSet, Texture, Buffer, Private::TimeStampManager>
    {
    public:
        static constexpr TiRHI::RhiApi Api = RhiApi::DirectX12;

        CommandList() = delete;
        ~CommandList() = default;
        RHI_MOVE_ONLY(CommandList);
        CommandList(Device& device);

        bool build();

        bool beginRecord();

        bool endRecord();

        void beginDebugLabel(std::string_view name, std::optional<std::span<const float, 4>> color = {});

        void endDebugLabel();

        void beginTimeStamp(std::string_view name);

        void endTimeStamp();

        bool beginRenderPass(const BeginRenderPass& beginRenderPass, RenderTargets& renderTargets);

        void endRenderPass();

        bool beginRendering(const BeginRendering& beginRendering, RenderTargets& renderTarget);

        void endRendering();

        void setViewPort(const Viewport& viewPort);

        void setScissors(const Rect2D& rect2d);

        // Explicit range
        void transitionResource(Texture& texture, ResourceState state, const TextureSubresourceRange& range);
        // whole texture at best
        void transitionResource(Texture& texture, ResourceState state);

        void transitionResource(Buffer& buffer, ResourceState state);

        void bindPipeline(_GraphicPipeline& graphicPipeline);

        void bindPipeline(_ComputePipeline& computePipeline);

        void bindDescriptorSet(const DescriptorSet& descriptorSet, uint32_t set);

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

        void dispatchImpl(uint32_t x, uint32_t y = 1, uint32_t z = 1);

        void pushConstant(void* data, size_t size);

        void upload2d(Texture& texture, std::span<const std::byte> data);

        void generateMipmaps(Texture& texture, ResourceState stateAfterOp);

        void uploadBuffer(Buffer& buffer, uint64_t offset, std::span<const std::byte> data);

        ID3D12GraphicsCommandList1* getCommandListNative()
        {
            return m_commandList.Get();
        }

        void markResourceFrame(uint64_t submisionValue);

    private:
        struct SetGraphicsRootDescriptorTable
        {
            uint32_t rootParamIndex;
            D3D12_GPU_DESCRIPTOR_HANDLE handle;
        };

        struct RecordState
        {
            ID3D12RootSignature* currentRootSignature = nullptr;
            void reset()
            {
                currentRootSignature = nullptr;
            }
        } m_recordStateD3D12;

        using TrackedResource =
            std::variant<Texture*, Sampler*, Buffer*, GraphicPipeline*, ComputePipeline*, Private::StagingBuffer>;

        std::vector<MComPtr<ID3D12CommandAllocator>> m_allocators;
        MComPtr<ID3D12GraphicsCommandList4> m_commandList;
        uint64_t m_lastSubmissionValue = 0;
        std::vector<TrackedResource> m_trackedResource;
        std::vector<D3D12_RESOURCE_BARRIER> m_barriers;

        void resetOnRecord();

        void bindDescriptorHeaps();

        void bindRootSignature(ID3D12RootSignature* rootSignature);

        void trackResource(Buffer& buffer);

        void trackResource(Sampler& sampler);

        void trackResource(Texture& texture);

        void trackResource(GraphicPipeline& graphicPipeline);

        void trackResource(ComputePipeline& computePipeline);

        void trackResource(RenderTargets& renderTarget);

        void trackResource(Private::StagingBuffer&& stagingBuffer);

        void trackResource(Private::StagingBuffer& stagingBuffer) = delete;

        void trackResource(const Private::StagingBuffer& stagingBuffer) = delete;

        const DirectX12::Private::D3D12DescriptorRootSignatureLayout* getRootOfBindedPipeline();
    };

} // namespace TiRHI::DirectX12

#endif // TITANIUM_DIRECTX12_COMMAND_LIST_H
