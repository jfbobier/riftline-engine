// SPDX-License-Identifier: MIT
#pragma once
#include "core.hpp"
#if defined(RIFT_NATIVE12)
#include "d12/device.hpp"
#else
namespace gpu {
using Device=ID3D11Device;
using DeviceContext=ID3D11DeviceContext;
using Buffer=ID3D11Buffer;
using Resource=ID3D11Resource;
using Texture2D=ID3D11Texture2D;
using Texture3D=ID3D11Texture3D;
using VertexShader=ID3D11VertexShader;
using PixelShader=ID3D11PixelShader;
using ComputeShader=ID3D11ComputeShader;
using ShaderResourceView=ID3D11ShaderResourceView;
using UnorderedAccessView=ID3D11UnorderedAccessView;
using RenderTargetView=ID3D11RenderTargetView;
using DepthStencilView=ID3D11DepthStencilView;
using DepthStencilState=ID3D11DepthStencilState;
using SamplerState=ID3D11SamplerState;
using RasterizerState=ID3D11RasterizerState;
using BlendState=ID3D11BlendState;
using InputLayout=ID3D11InputLayout;
using Query=ID3D11Query;
}
#endif
