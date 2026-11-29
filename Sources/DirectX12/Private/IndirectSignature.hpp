#ifndef TITANIUM_DIRECTX12_INDIRECY_SIGNATURE_H
#define TITANIUM_DIRECTX12_INDIRECY_SIGNATURE_H

#include <Titanium/Log.hpp>
#include <DirectX12/DirectX12-Header.hpp>

namespace TiRHI::DirectX12::Private
{
    template<typename Command>
    MComPtr<ID3D12CommandSignature> createCommandSignature(ID3D12Device* device, D3D12_INDIRECT_ARGUMENT_TYPE type)
    {
        D3D12_INDIRECT_ARGUMENT_DESC argument{};
        argument.Type = type;

        D3D12_COMMAND_SIGNATURE_DESC desc{};
        desc.ByteStride = sizeof(Command);
        desc.NumArgumentDescs = 1;
        desc.pArgumentDescs = &argument;

        MComPtr<ID3D12CommandSignature> signature;

        HRESULT result = device->CreateCommandSignature(&desc, nullptr, IID_PPV_ARGS(&signature));
        if (FAILED(result))
        {
            RHI_LOG_FATAL(L"Failed to create command signature", RhiApi::DirectX12);
        }

        return signature;
    }

} // TiRHI::DirectX12::Private

#endif // TITANIUM_DIRECTX12_INDIRECY_SIGNATURE_H
