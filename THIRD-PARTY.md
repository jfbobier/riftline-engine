# Engine dependencies

Original engine code is distributed under the [MIT license](LICENSE).

## Optional NVIDIA DLSS

The public [Streamline headers](engine/vendor/streamline) are from [NVIDIA Streamline 2.14.16](https://github.com/NVIDIA-RTX/Streamline/tree/625db07d4bca5abc67d781c42af7e7fb0761f1b6/include) with whitespace normalized. See the [MIT notice](engine/vendor/streamline/LICENSE.txt). The optional DLSS runtime is a separate download under [NVIDIA's terms](https://github.com/NVIDIA/DLSS/blob/main/LICENSE.txt). See [setup and testing](engine/DLSS.md).

## Radiance

Riftline uses the fitted coefficients from [selfshadow/ltc_code](https://github.com/selfshadow/ltc_code) for rectangular lights. Credit goes to Eric Heitz, Jonathan Dupuy, Stephen Hill and David Neubelt for [Real-Time Polygonal-Light Shading with Linearly Transformed Cosines](https://eheitzresearch.wordpress.com/415-2/), ACM Transactions on Graphics (Proceedings of ACM SIGGRAPH 2016) 35(4), 2016.

The other six implementations are original Riftline code informed by [Filament](https://github.com/google/filament) for GGX filtering, [MJP’s Shadows](https://github.com/TheRealMJP/Shadows) for stable cascades, [UnrealEngineSkyAtmosphere](https://github.com/sebh/UnrealEngineSkyAtmosphere) for sky scattering, [Wicked Engine](https://github.com/turanszkij/WickedEngine) for rain and particles, [Intel XeGTAO](https://github.com/GameTechDev/XeGTAO) for horizon integration and [StereoKit](https://github.com/StereoKit/StereoKit) for instanced stereo. See the [implementation notes](engine/RADIANCE.md) and [upstream notices](engine/vendor/radiance).

The [LTC license](engine/vendor/radiance/ltc-LICENSE.txt) and paper credit apply to the bundled binary coefficients. Preserve the notice with source and binary distributions. The remaining projects are design references. Their notices are included for attribution.

- [Filament, Apache 2.0](engine/vendor/radiance/filament-LICENSE.txt)
- [Shadows, MIT](engine/vendor/radiance/MJP-LICENSE.txt)
- [UnrealEngineSkyAtmosphere, MIT](engine/vendor/radiance/Atmosphere-LICENSE.txt)
- [Wicked Engine, MIT](engine/vendor/radiance/WickedEngine-LICENSE.txt)
- [XeGTAO, MIT](engine/vendor/radiance/XeGTAO-LICENSE.txt)
- [StereoKit, MIT](engine/vendor/radiance/StereoKit-LICENSE.txt)

## Godot Engine

Copyright (c) 2014-present Godot Engine contributors. Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur. See the [Godot MIT notice](engine/Godot-LICENSE.txt) and [source references and adaptations](engine/GODOT.md).

## Khronos OpenXR SDK 1.1.53

The unmodified Windows x64 loader DLL, import library and three interface headers are from the [official release](https://github.com/KhronosGroup/OpenXR-SDK-Source/releases/tag/release-1.1.53). Copyright 2017–2025 The Khronos Group Inc. and the contributors identified in the source. The upstream Windows package includes the [Apache 2.0 license](engine/vendor/openxr/LICENSE). The interface headers and several loader sources carry the Apache-2.0 OR MIT identifier. All upstream notices and per-file license choices remain in effect.

The [matching SDK source archive](engine/vendor/openxr/OpenXR-SDK-1.1.53.zip) contains the generated loader source, third-party notices, build files and all accompanying licenses from [the release tag](https://github.com/KhronosGroup/OpenXR-SDK/tree/release-1.1.53). JsonCpp's [license](engine/vendor/openxr/JsonCpp-LICENSE) is included separately. The CMake option `-DDYNAMIC_LOADER=ON` selects a DLL build. See the SDK's own README for details.

| File | SHA-256 |
|---|---|
| Official openxr_loader_windows-1.1.53.zip | `8e9648aeaad235aada2cdd6b1c3bb834437d68a87130c5435bae5e9ab13f5764` |
| openxr_loader.dll | `fed37528996fd91960abe747ee7abb0b7d940827556acbb88c36696950e28528` |
| SDK source archive as downloaded | `9c67c2d158f8b71a19d9d0b1e73043681cc4df6e90d207417a964b8d6aee1766` |

## Vorbis decoder

[stb_vorbis.c](engine/vendor/stb_vorbis.c) v1.25 by Sean Barrett and contributors, retrieved from [nothings/stb](https://github.com/nothings/stb/blob/master/stb_vorbis.c). The full MIT license and public domain alternative are included at the end of the source file. The game uses the MIT option. The file SHA-256 is `97a8febc738e6a29fafc8d8bc557c7f17ad3db7ba6544485f59395cc6008b764`.

## OpenXR test harness

The [harness](engine/harness/README.md) includes the Windows runtime subset of [OpenXR Simulator 1.7.1](https://github.com/elliotttate/OpenXR-Simulator/tree/692a66de570189b29c684f48c6ef306a07d5764f), copyright 2025 OpenXR Simulator Contributors, under the [MIT license](engine/harness/Simulator-LICENSE). The [source archive](engine/harness/simulator-src.zip) includes the modified preview cleanup and test controller sequences. The included OpenXR and Vulkan C headers retain their per-file notices, including Apache 2.0 and MIT alternatives where stated. 

Khronos OpenXR SDK 1.1.53 supplies the x64 loader and the unmodified [core validation layer](engine/harness/validation) under the [SDK license](engine/harness/validation/LICENSE). See the [matching Khronos release](https://github.com/KhronosGroup/OpenXR-SDK-Source/releases/tag/release-1.1.53) for the layer source. The loader included with the probe is the same as the one at the package root.

## System components

Windows, the Microsoft compiler and system libraries, GPU drivers, the user's headset runtime and any streaming bridge remain under their respective licenses. This archive does not include a headset runtime, graphics driver or streaming client.
## Simulation, navigation and motion

The build uses the following source subsets. The archive [native-src.zip](engine/vendor/native-src.zip) contains the Jolt, ozz and Recast sources used to compile this build. See the [repack script](engine/tools/pack-dependencies.py) for input hashes and the file selection. Each library retains its upstream license.

| Project | Use | Included license |
|---|---|---|
| [Jolt Physics 5.7.0](https://github.com/jrouwe/JoltPhysics/releases/tag/v5.7.0) | Rigid bodies and swing-twist constraints | [MIT](engine/vendor/jolt-LICENSE.txt) |
| [ozz-animation 0.17.0](https://github.com/guillaumeblanc/ozz-animation/releases/tag/0.17.0) | Transform tracks, compressed sampling and blending | [MIT](engine/vendor/ozz-LICENSE.txt) |
| [Recast and Detour 1.6.0](https://github.com/recastnavigation/recastnavigation/releases/tag/v1.6.0) | Walkable surfaces and paths | [zlib](engine/vendor/recast-LICENSE.txt) |
| [RVO2 9f741bb](https://github.com/snape/RVO2/tree/9f741bbed308086f835abc9c3d44c612798a9962) | Reciprocal crowd avoidance | [Apache 2.0](engine/vendor/rvo2/LICENSE) |

[RVO2 sources](engine/vendor/rvo2) include an added static-link Export.h that supplies an empty RVO_EXPORT macro. The upstream algorithm and its copyright notices are retained.
