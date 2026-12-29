# Riftline brand kit

![Riftline banner](riftline-banner.jpg)

The open source VR-first agentic game engine SDK

The folded R leaves a narrow opening between its strokes, echoing the illuminated cut in the landscape. Use the full logo on a title page and the square icon in launchers. The banner is promotional artwork. The “Riftline” lettering is drawn as vector paths.

| Asset | File |
| --- | --- |
| Windows desktop and application icon | [ICO with 10 sizes](riftline.ico) |
| Square avatar | [1024 px PNG](riftline-icon.png) · [SVG](riftline-icon.svg) |
| Transparent symbol | [SVG](riftline-mark.svg) · [256 px PNG](riftline-mark.png) |
| Logo on dark backgrounds | [Horizontal logo](riftline-logo.svg) · [Wordmark](riftline-wordmark.svg) |
| Logo on light backgrounds | [SVG](riftline-on-light.svg) |
| Wide cover | [2172 × 724 JPEG](riftline-banner.jpg) · [Vector foreground](riftline-cover.svg) · [Key art](riftline-art.png) |
| Production record | [Artwork prompt](PROMPT.md) |

## Use on Windows

The source build embeds the icon in `rift-sdk.exe` and `xr-probe.exe`. To use it on a desktop shortcut, keep the ICO in a stable folder, open the shortcut's **Properties**, choose **Change Icon** and browse to `riftline.ico`. The file contains 16, 20, 24, 32, 40, 48, 64, 96, 128 and 256 px images.

## Colors and reproduction

Midnight `#04121F`, ice `#CDFEF1`, mint `#56F5DA`, cyan `#1FB4DD` and blue `#009BC3`. The lettering needs no external font. Keep the original proportions and leave clear space around the symbol.

The SVG files are the editable vector masters. The key art is a separate raster image. Rebuild the PNG, ICO and banner from the repository root with ImageMagick 7 and SVG support in PowerShell.

```powershell
.\engine\tools\Export-Brand.ps1
```

The game and SDK build from the checked-in Windows icons without ImageMagick. The project supplies these assets under its [MIT license](../../LICENSE).
