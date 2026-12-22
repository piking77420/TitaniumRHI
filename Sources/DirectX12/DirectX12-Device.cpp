#include <DirectX12-Device.hpp>

#include <array>
#include <format>

#include <Titanium/Log.hpp>
#include <DirectX12/DirectX12-RHI.hpp>
#include <DirectX12/DirectX12-Utils.hpp>
#include <DirectX12/DirectX12-CommandList.hpp>
#include <DirectX12/DirectX12-AcquireFrame.hpp>
#include <DirectX12/Private/IndirectSignature.hpp>

namespace TiRHI::DirectX12
{

#if defined(TITANIUM_VALIDATION_LAYER)
    void validationLayersDebugCallback(D3D12_MESSAGE_CATEGORY category, D3D12_MESSAGE_SEVERITY severity,
                                       D3D12_MESSAGE_ID iD, LPCSTR description, [[mayeb_unused]] void* context)
    {
        using namespace std::literals;

        std::wstring_view categoryStr;

        switch (category)
        {
        case D3D12_MESSAGE_CATEGORY_APPLICATION_DEFINED:
            categoryStr = L"Application Defined"sv;
            break;
        case D3D12_MESSAGE_CATEGORY_MISCELLANEOUS:
            categoryStr = L"Miscellaneous"sv;
            break;
        case D3D12_MESSAGE_CATEGORY_INITIALIZATION:
            categoryStr = L"Initialization"sv;
            break;
        case D3D12_MESSAGE_CATEGORY_CLEANUP:
            categoryStr = L"Cleanup"sv;
            break;
        case D3D12_MESSAGE_CATEGORY_COMPILATION:
            categoryStr = L"Compilation"sv;
            break;
        case D3D12_MESSAGE_CATEGORY_STATE_CREATION:
            categoryStr = L"State Creation"sv;
            break;
        case D3D12_MESSAGE_CATEGORY_STATE_SETTING:
            categoryStr = L"State Setting"sv;
            break;
        case D3D12_MESSAGE_CATEGORY_STATE_GETTING:
            categoryStr = L"State Getting"sv;
            break;
        case D3D12_MESSAGE_CATEGORY_RESOURCE_MANIPULATION:
            categoryStr = L"Resource Manipulation"sv;
            break;
        case D3D12_MESSAGE_CATEGORY_EXECUTION:
            categoryStr = L"Execution"sv;
            break;
        case D3D12_MESSAGE_CATEGORY_SHADER:
            categoryStr = L"Shader"sv;
            break;
        default:
            categoryStr = L"Unknown"sv;
            break;
        }

        std::wstring dets = std::format(L"ID[{}]\tCategory[{}]", static_cast<int>(iD), categoryStr);

        switch (severity)
        {
        case D3D12_MESSAGE_SEVERITY_CORRUPTION:
            RHI_LOG_FATAL(std::format(L"Validation Layer: {}", dets), RhiApi::DirectX12);
            break;
        case D3D12_MESSAGE_SEVERITY_ERROR:
            RHI_LOG_ERROR(std::format(L"Validation Layer: {}", dets), RhiApi::DirectX12);
            break;
        case D3D12_MESSAGE_SEVERITY_WARNING:
            RHI_LOG_WARNING(std::format(L"Validation Layer: {}", dets), RhiApi::DirectX12);
            break;
        case D3D12_MESSAGE_SEVERITY_INFO:
            return;
        case D3D12_MESSAGE_SEVERITY_MESSAGE:
        default:
            RHI_LOG_INFO(std::format(L"Validation Layer: {}", dets), RhiApi::DirectX12);
            break;
        }
    }
#endif

    Device::Device(RHI& rhi)
        : BaseDevice(rhi)
    {
    }

    Device::~Device()
    {
#if defined(TITANIUM_VALIDATION_LAYER)
        // Validation Layers (device-level)
        if (VLayerCallbackCookie)
        {
            MComPtr<ID3D12InfoQueue1> infoQueue = nullptr;

            const HRESULT hrQueryInfoQueue = m_device->QueryInterface(IID_PPV_ARGS(&infoQueue));
            if (SUCCEEDED(hrQueryInfoQueue))
            {
                infoQueue->UnregisterMessageCallback(VLayerCallbackCookie);
                VLayerCallbackCookie = 0;
            }
        }
#endif // defined(TITANIUM_VALIDATION_LAYER)

        if (m_synchronization.waitFenceEvent)
        {
            CloseHandle(m_synchronization.waitFenceEvent);
        }

        if (m_synchronization.frameFenceEvent)
        {
            CloseHandle(m_synchronization.frameFenceEvent);
        }

        m_device = nullptr;
    }

    bool Device::build([[maybe_unused]] Surface& surface, const std::span<const Adapter>& adapters,
                       std::optional<size_t> index)
    {
        if (IDXGIFactory6* factory = getRHI().getNativeFactory())
        {
            onBuild(adapters, index);
            const std::vector<MComPtr<IDXGIAdapter1>>& nativeAdapter = Internal::getAllNativeAdapters(factory);
#undef min;
            if (m_adapterIndex >= nativeAdapter.size())
                return false;

            const MComPtr<IDXGIAdapter1>& adapter = nativeAdapter[m_adapterIndex];

            const bool success = createDevice(nativeAdapter[m_adapterIndex]);
            m_adapter = adapters[m_adapterIndex];
            if (!m_adapter.supportFeatures<AdapterFeatures::BindlessSet>())
                std::erase(m_featuresEnable, AdapterFeatures::BindlessSet);
            onCreateDeviceSuccess(adapters[m_adapterIndex], success);
            return success && initMemoryAllocator(adapter) &&
                   m_cpuImageAllocator.setDescriptorHeapType(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV)
                       .build(*this, false) &&
                   m_cpuSamplerAllocator.setDescriptorHeapType(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER)
                       .build(*this, false) &&
                   m_descriptorAllocatorDsv
                       .setDescriptorHeapType(D3D12_DESCRIPTOR_HEAP_TYPE::D3D12_DESCRIPTOR_HEAP_TYPE_DSV)
                       .build(*this) &&
                   m_descriptorAllocatorRtv
                       .setDescriptorHeapType(D3D12_DESCRIPTOR_HEAP_TYPE::D3D12_DESCRIPTOR_HEAP_TYPE_RTV)
                       .build(*this) &&
                   m_descriptorAllocatorSampler
                       .setDescriptorHeapType(D3D12_DESCRIPTOR_HEAP_TYPE::D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER)
                       .build(*this) &&
                   m_descriptorAllocatorCbvSrvUav
                       .setDescriptorHeapType(D3D12_DESCRIPTOR_HEAP_TYPE::D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV)
                       .build(*this) &&
                   m_descritproManager.build(*this) && m_mipGenerator.build(*m_device.Get()) && initDrawIndirect();
        }
        RHI_LOG_FATAL(L"Factory was null in device creating", RhiApi::DirectX12);

        return false;
    }

    bool Device::createDevice(const MComPtr<IDXGIAdapter1>& adapter1)
    {
        MComPtr<IDXGIAdapter3> adapter;
        HRESULT hr = adapter1.As(&adapter);
        if (FAILED(hr))
        {
            // IDXGIAdapter1 does not expose IDXGIAdapter3
            RHI_LOG_ERROR(L"Failed to create an IDXGIAdapter3 from IDXGIAdapter1", RhiApi::DirectX12);
            return false;
        }

        const HRESULT hrDeviceCreated =
            D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&m_device));
        if (FAILED(hrDeviceCreated))
        {
            RHI_LOG_ERROR(std::format(L"Create Device failed! \n Error Code: {}", hrDeviceCreated), RhiApi::DirectX12);
            return false;
        }
        else
        {
            const std::wstring name = getNameW().empty() ? L"Main Device" : getNameW();
            m_device->SetName(name.data());
            RHI_LOG_INFO(std::format(L"Create Device Success! Name: {}", name), RhiApi::DirectX12);
        }

#if defined(TITANIUM_VALIDATION_LAYER)
        // Validation Layers (device-level) /* 0002-1 */
        {
            MComPtr<ID3D12InfoQueue1> infoQueue = nullptr;

            const HRESULT hrQueryInfoQueue = m_device->QueryInterface(IID_PPV_ARGS(&infoQueue));
            if (SUCCEEDED(hrQueryInfoQueue))
            {
                //  we ignore those message intentially
                // TODO LOOK If using an default clear value for texture is better
                std::array ignoredMessageIds{D3D12_MESSAGE_ID_CLEARRENDERTARGETVIEW_MISMATCHINGCLEARVALUE,
                                             D3D12_MESSAGE_ID_CLEARDEPTHSTENCILVIEW_MISMATCHINGCLEARVALUE};
                D3D12_INFO_QUEUE_FILTER filter{};
                filter.DenyList.NumIDs = static_cast<UINT>(ignoredMessageIds.size());
                filter.DenyList.pIDList = ignoredMessageIds.data();
                const HRESULT hrAddFilter = infoQueue->AddStorageFilterEntries(&filter);
                if (FAILED(hrAddFilter))
                {
                    RHI_LOG_ERROR(std::format(L"Failed to filter D3D12 clear-value warnings: {}", hrAddFilter),
                                  RhiApi::DirectX12);
                }

                /**
                 * Cookie must be provided to properly register message callback (and unregister later).
                 * Set nullptr as cookie will not crash (and no error) but won't work.
                 */
                infoQueue->RegisterMessageCallback(&validationLayersDebugCallback,
                                                   static_cast<D3D12_MESSAGE_CALLBACK_FLAGS>(0), nullptr,
                                                   &VLayerCallbackCookie);

                infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_CORRUPTION, true);
                infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_ERROR, true);
                infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_WARNING, true);
            }
            else
            {
                RHI_LOG_INFO(
                    std::format(L"Device query info queue to enable validation layers failed. \n Error Code: {}",
                                hrQueryInfoQueue),
                    RhiApi::DirectX12);
            }
        }

#if 0
        TiRHI::DirectX12::MComPtr<ID3D12InfoQueue> infoQueue;

        if (SUCCEEDED(m_device->QueryInterface(IID_PPV_ARGS(&infoQueue))))
        {
            // if infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_ERROR, true) it should break
            infoQueue->AddApplicationMessage(D3D12_MESSAGE_SEVERITY_ERROR, "TitaniumRHI test D3D12 error");
        }
#endif

#endif // defined(TITANIUM_VALIDATION_LAYER)

        return createUniqueQueue() && createSynchronisation() && queryOptions();
    }

    bool Device::createUniqueQueue()
    {
        const D3D12_COMMAND_QUEUE_DESC desc{
            .Type = D3D12_COMMAND_LIST_TYPE_DIRECT,
            .Flags = D3D12_COMMAND_QUEUE_FLAG_NONE,
        };

        const HRESULT hrGFXCmdQueueCreated = m_device->CreateCommandQueue(&desc, IID_PPV_ARGS(&m_graphicsQueue));
        if (FAILED(hrGFXCmdQueueCreated))
        {
            RHI_LOG_ERROR(std::format(L"Create Graphics Queue failed!\nError Code: {}", hrGFXCmdQueueCreated),
                          RhiApi::DirectX12);
            return false;
        }
        else
        {
            const LPCWSTR name = L"GraphicsQueue";
            m_graphicsQueue->SetName(name);
            RHI_LOG_INFO(L"Create Graphics Queue success.", RhiApi::DirectX12);
        }
        return true;
    }

    bool Device::createSynchronisation()
    {
        m_synchronization.waitFenceEvent = CreateEvent(nullptr, false, false, nullptr);
        if (!m_synchronization.waitFenceEvent)
        {
            RHI_LOG_ERROR(L"Create Device Fence Event failed!", RhiApi::DirectX12);
            return false;
        }
        else
        {
            RHI_LOG_INFO(L"Create Device Fence Event success.", RhiApi::DirectX12);
        }

        const HRESULT hrDeviceFenceCreated =
            m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_synchronization.waitFence));
        if (FAILED(hrDeviceFenceCreated))
        {
            RHI_LOG_ERROR(std::format(L"Create Device Fence failed! \nError Code: {}", hrDeviceFenceCreated),
                          RhiApi::DirectX12);
            return false;
        }
        else
        {
            const LPCWSTR name = L"DeviceFence";
            m_synchronization.waitFence->SetName(name);

            RHI_LOG_INFO(L"Create Device Fence success.", RhiApi::DirectX12);
        }

        {
            m_synchronization.frameFenceValue.resize(getRHI().getFrameInFlight());
            m_synchronization.frameFenceEvent = CreateEvent(nullptr, false, false, nullptr);

            if (!m_synchronization.frameFenceEvent)
            {
                RHI_LOG_ERROR(L"Create SwapChain Fence Event failed!", RhiApi::DirectX12);

                return false;
            }

            const HRESULT hrSwapChainFenceCreated =
                m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_synchronization.frameFence));

            if (FAILED(hrSwapChainFenceCreated))
            {
                RHI_LOG_ERROR(std::format(L"Create SwapChain Fence failed!\nError Code: {}", hrSwapChainFenceCreated),
                              RhiApi::DirectX12);

                return false;
            }

            constexpr std::wstring_view name = L"SwapchainFence";

            m_synchronization.waitFence->SetName(name.data());

            RHI_LOG_INFO(std::format(L"Create SwapChain Fence success.\nHandle: {}, Name: {}",
                                     static_cast<void*>(m_synchronization.waitFence.Get()), name),
                         RhiApi::DirectX12);
        }

        return true;
    }

    bool Device::queryOptions()
    {
        D3D12_FEATURE_DATA_D3D12_OPTIONS5 options5{};

        HRESULT hr = m_device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5, &options5, sizeof(options5));

        if (SUCCEEDED(hr))
        {
            D3D12_RENDER_PASS_TIER tier = options5.RenderPassesTier;

            switch (tier)
            {
            case D3D12_RENDER_PASS_TIER_0:
                RHI_LOG_INFO(L"D3D12 Render Pass Tier 0: Runtime emulation, no native driver support.",
                             RhiApi::DirectX12);
                break;

            case D3D12_RENDER_PASS_TIER_1:
                RHI_LOG_INFO(L"D3D12 Render Pass Tier 1: Native driver support with optimized RTV/DSV operations.",
                             RhiApi::DirectX12);
                break;

            case D3D12_RENDER_PASS_TIER_2:
                RHI_LOG_INFO(L"D3D12 Render Pass Tier 2: Native driver support with optimized RTV/DSV and UAV writes.",
                             RhiApi::DirectX12);
                break;

            default:
                RHI_LOG_WARNING(L"Unknown D3D12 Render Pass Tier.", RhiApi::DirectX12);
                break;
            }
        }
        else
        {
            RHI_LOG_ERROR(L"Failed to check support for option5", RhiApi::DirectX12);
        }

        return true;
    }

    void Device::wait()
    {
        // Schedule a Signal command in the queue.
        m_graphicsQueue->Signal(m_synchronization.waitFence.Get(), m_synchronization.waitFenceValue);

        // Wait until the fence has been processed.
        m_synchronization.waitFence->SetEventOnCompletion(m_synchronization.waitFenceValue,
                                                          m_synchronization.waitFenceEvent);
        WaitForSingleObjectEx(m_synchronization.waitFenceEvent, INFINITE, false);

        // Increment for next use.
        ++m_synchronization.waitFenceValue;
    }

    void Device::beginFrame()
    {
        const size_t currentFrame = getRHI().getCurrentFrameSlot();

        const UINT64 currFenceValue = m_synchronization.frameFenceValue[currentFrame];
        UINT64 completedValue = m_synchronization.frameFence->GetCompletedValue();
        // If the next frame is not ready to be rendered yet, wait until it is ready.
        if (completedValue < currFenceValue)
        {
            // on finish gpu job set this value
            const HRESULT hrSetEvent =
                m_synchronization.frameFence->SetEventOnCompletion(currFenceValue, m_synchronization.frameFenceEvent);
            if (FAILED(hrSetEvent))
            {
                RHI_LOG_ERROR(std::format(L"Fence SetEventOnCompletion failed.\nError Code: {}", hrSetEvent),
                              RhiApi::DirectX12);
                return;
            }

            // wait
            WaitForSingleObjectEx(m_synchronization.frameFenceEvent, INFINITE, FALSE);
        }
        completedValue = m_synchronization.frameFence->GetCompletedValue(); // update if we waited
        m_deferredDeletionQueue.collect(completedValue);
        m_completedFrame = static_cast<uint64_t>(completedValue);
        m_recordedFrame = m_synchronization.nextFrameFenceValue + 1;
    }

    bool Device::isSupportingCompute() const
    {
        const auto type = m_graphicsQueue->GetDesc().Type;

        return type == D3D12_COMMAND_LIST_TYPE_DIRECT || type == D3D12_COMMAND_LIST_TYPE_COMPUTE;
    }

    void Device::submitPresent(std::span<const SubmitPresentDesc> submitPresentDesc)
    {
        const UINT64 fenceValue = ++m_synchronization.nextFrameFenceValue;

        for (const auto& desc : submitPresentDesc)
            desc.commandList->markResourceFrame(fenceValue);

        // Execute cmd lists
        {
            std::vector<ID3D12CommandList*> cmdListsArr;
            cmdListsArr.reserve(submitPresentDesc.size());
            for (auto& submitPresentDesc : submitPresentDesc)
                cmdListsArr.emplace_back(submitPresentDesc.commandList->getCommandListNative());
            m_graphicsQueue->ExecuteCommandLists(static_cast<UINT>(cmdListsArr.size()), cmdListsArr.data());
        }

        // sync part
        // when gpu is done set the nect value of the fence
        const HRESULT hrFenceSignal = m_graphicsQueue->Signal(m_synchronization.frameFence.Get(), fenceValue);

        if (FAILED(hrFenceSignal))
        {
            RHI_LOG_ERROR(std::format(L"SwapChain Fence Signal failed!\nError Code: {}", hrFenceSignal),
                          RhiApi::DirectX12);
        }

        m_synchronization.frameFenceValue[getRHI().getCurrentFrameSlot()] = fenceValue;

        // Present
        for (auto& submitPresentDesc : submitPresentDesc)
        {
            for (auto& acquireFrame : submitPresentDesc.acquireFrames)
            {
                // Automatically present using internal present queue if possible.
                const HRESULT hrPresent =
                    acquireFrame.getSwapChainNativeHandle()->Present(acquireFrame.getVsync() ? 1 : 0, 0);

                if (FAILED(hrPresent))
                {
                    RHI_LOG_ERROR(std::format(L"SwapChain Present failed!\nError Code: {}", hrPresent),
                                  RhiApi::DirectX12);
                }
            }
        }
    }

    bool Device::initDescriptorAllocator()
    {
        return m_descriptorAllocatorSampler.setDescriptorHeapType(D3D12_DESCRIPTOR_HEAP_TYPE_RTV).build(*this) &&
               m_descriptorAllocatorSampler.setDescriptorHeapType(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER).build(*this);
    }

    bool Device::initMemoryAllocator(const MComPtr<IDXGIAdapter1>& adapter1)
    {
        D3D12MA::ALLOCATOR_DESC desc = {};

        desc.pDevice = m_device.Get();
        desc.pAdapter = adapter1.Get();
        // Keep allocator heaps zero-initialized; render/depth resources may be partially cleared.
        desc.Flags =
            static_cast<D3D12MA::ALLOCATOR_FLAGS>(static_cast<int>(D3D12MA_RECOMMENDED_ALLOCATOR_FLAGS) &
                                                  ~static_cast<int>(D3D12MA::ALLOCATOR_FLAG_DEFAULT_POOLS_NOT_ZEROED));

        return SUCCEEDED(D3D12MA::CreateAllocator(&desc, m_allocator.ReleaseAndGetAddressOf()));
    }

    bool Device::initDrawIndirect()
    {
        auto feat = getFeaturesEnable();
        const bool isSupported =
            std::ranges::find(getFeaturesEnable(), TiRHI::AdapterFeatures::DrawIndirect) != feat.end();
        if (!isSupported)
            return false;

        m_drawIndirectSignatures.drawSignature = DirectX12::Private::createCommandSignature<DrawIndexedIndirectCommand>(
            m_device.Get(), D3D12_INDIRECT_ARGUMENT_TYPE_DRAW);
        m_drawIndirectSignatures.drawIndexedSignature =
            DirectX12::Private::createCommandSignature<DrawIndexedIndirectCommand>(
                m_device.Get(), D3D12_INDIRECT_ARGUMENT_TYPE_DRAW_INDEXED);

        m_drawSignatures.drawSignature = DirectX12::Private::createCommandSignature<DrawIndirectCommand>(
            m_device.Get(), D3D12_INDIRECT_ARGUMENT_TYPE_DRAW);
        m_drawSignatures.drawIndexedSignature = m_drawIndirectSignatures.drawIndexedSignature;

        // TODO check if support mesh shader
        // m_dispatchSignature =
        //   createCommandSignature<DispatchIndirectCommand>(m_device, D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH);

        return m_drawIndirectSignatures.drawIndexedSignature && m_drawIndirectSignatures.drawSignature &&
               m_drawSignatures.drawSignature;
    }

}
