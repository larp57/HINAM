#pragma once
#include <d3d11.h>
#include <filesystem>
// Export the swapchain backbuffer as PNG.
bool save_render_png(ID3D11Device* device, ID3D11DeviceContext* context,
                     IDXGISwapChain* swapchain, const std::filesystem::path& path);
