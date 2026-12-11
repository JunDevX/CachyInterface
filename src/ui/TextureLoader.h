#pragma once

#include <windows.h>

#include <d3d11.h>

// Decodes a PNG stored as an RCDATA resource and uploads it to the GPU.
// Returns nullptr on failure.
ID3D11ShaderResourceView* CreateTextureFromResource(HINSTANCE instance, int resourceId, ID3D11Device* device,
                                                    int* outWidth, int* outHeight);
