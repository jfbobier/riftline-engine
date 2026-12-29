# SPDX-License-Identifier: MIT
param([string]$Dxc='dxc.exe')
$ErrorActionPreference='Stop'
$src=Join-Path $PSScriptRoot '..\include\rift'
& $Dxc -E TransportCS -T cs_6_5 -D INLINE_DXR=1 -O3 -Fo "$src\d12\transport.dxil" "$src\transport.hlsl"
if ($LASTEXITCODE) {throw 'Inline DXR shader compilation failed'}
