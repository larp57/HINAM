#include "preview.hpp"
#include <wincodec.h>
#include <wrl/client.h>
#include <vector>

using Microsoft::WRL::ComPtr;
bool save_render_png(ID3D11Device* device, ID3D11DeviceContext* context,
                     IDXGISwapChain* swapchain, const std::filesystem::path& path) {
    ComPtr<ID3D11Texture2D> source, staging;
    if (FAILED(swapchain->GetBuffer(0, IID_PPV_ARGS(source.GetAddressOf())))) return false;
    D3D11_TEXTURE2D_DESC desc{}; source->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING; desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ; desc.MiscFlags = 0;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, staging.GetAddressOf()))) return false;
    context->CopyResource(staging.Get(), source.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;
    std::vector<BYTE> pixels(desc.Width * desc.Height * 4);
    for (UINT y = 0; y < desc.Height; ++y) {
        const auto* src = static_cast<const BYTE*>(mapped.pData) + y * mapped.RowPitch;
        auto* dst = pixels.data() + y * desc.Width * 4;
        for (UINT x = 0; x < desc.Width; ++x) {
            dst[4*x] = src[4*x+2]; dst[4*x+1] = src[4*x+1];
            dst[4*x+2] = src[4*x]; dst[4*x+3] = 255;
        }
    }
    context->Unmap(staging.Get(), 0);
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                               IID_PPV_ARGS(factory.GetAddressOf()))) ||
        FAILED(factory->CreateStream(stream.GetAddressOf())) ||
        FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) ||
        FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.GetAddressOf())) ||
        FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
        FAILED(encoder->CreateNewFrame(frame.GetAddressOf(), nullptr)) ||
        FAILED(frame->Initialize(nullptr)) || FAILED(frame->SetSize(desc.Width, desc.Height))) return false;
    auto format = GUID_WICPixelFormat32bppBGRA;
    if (FAILED(frame->SetPixelFormat(&format)) || format != GUID_WICPixelFormat32bppBGRA ||
        FAILED(frame->WritePixels(desc.Height, desc.Width * 4, static_cast<UINT>(pixels.size()), pixels.data())) ||
        FAILED(frame->Commit()) || FAILED(encoder->Commit())) return false;
    return true;
}
