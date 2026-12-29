# SPDX-License-Identifier: MIT
# Optional design tool. Windows builds use the checked-in ICO files.
[CmdletBinding()]
param([string]$Folder=(Join-Path $PSScriptRoot '..\brand'), [string]$Name='riftline')
$ErrorActionPreference='Stop'
$base=Join-Path (Resolve-Path -LiteralPath $Folder).Path $Name
function Invoke-BrandExport {
    & magick.exe @args
    if($LASTEXITCODE){throw "ImageMagick exited with $LASTEXITCODE"}
}
# Render the vector layer on the full-size key art. Neither the Windows
# executable nor the README viewer needs a font or SVG rasterizer.
Invoke-BrandExport "$base-art.png" '(' -background none "$base-cover.svg" ')' -composite -strip -quality 94 -sampling-factor 4:4:4 "$base-banner.jpg"
Invoke-BrandExport -background none -density 384 "$base-icon.svg" -resize 1024x1024 -strip -depth 8 "PNG32:$base-icon.png"
Invoke-BrandExport "$base-icon.png" -define 'icon:auto-resize=256,128,96,64,48,40,32,24,20,16' "$base.ico"
Invoke-BrandExport -background none -density 192 "$base-mark.svg" -resize 256x256 -strip -depth 8 "PNG32:$base-mark.png"
