# Scenery for Riftline

Use the [offline converter](tools/scenery.py) for static 3D scans and the [C++20 header](include/rift/scenery.hpp) for runtime loading and distance selection. The converter runs independently of the game, a headset, Blender and the Windows build. Python packages are offline authoring dependencies. Playing games that use the pack only requires their baked data.

## Bake a model

Use a trusted, indexed binary glTF 2.0 mesh with embedded images, vertex normals, TEXCOORD_0 and a base color or diffuse texture per material. Bake transforms into the scene or use node transforms. Set local +Y to up and +Z toward the viewer. The converter fits the mesh to the requested dimensions in metres, with the pivot in the middle of its footprint. Author collision separately.

From the checkout root in Linux or WSL, with uv and Python 3.13 available, run

```sh
uv venv --python 3.13 /tmp/rift-bake
source /tmp/rift-bake/bin/activate
uv pip install -r engine/tools/requirements-scenery.txt
mkdir -p /tmp/rift-cache
```

Put a model named `Pump.glb` in that directory. This example makes a one-item catalog with the digest of your own file. Check that you have permission to use it. Edit the physical dimensions, credit and license in the catalog.

```sh
digest=$(sha256sum /tmp/rift-cache/Pump.glb | cut -d' ' -f1)
cat > /tmp/rift-cache/manifest.json <<EOF
[
  {
    "id": "Pump",
    "creator": "Your name",
    "license": "Your license URL",
    "sha256": "$digest",
    "dimensions": [1.3, 0.82, 1.12],
    "triangles": 15000, "resolution": 1024,
    "roughness": 0.62, "metal": 0.38, "gain": 1.0
  }
]
EOF
python engine/tools/scenery.py /tmp/rift-cache --manifest /tmp/rift-cache/manifest.json --output /tmp/rift-build
python engine/tools/scenery.py /tmp/rift-cache --manifest /tmp/rift-cache/manifest.json --output /tmp/rift-build --check
```

For a catalog, pass `--only Pump OtherID` to rebake selected entries. Each item is checked before replacing its files. The default output is the directory containing the manifest. `--check` validates cooked data independently of the original models. Never open untrusted GLBs without review. This is a build tool, with no network use in the renderer.

| Optional input | Meaning |
|---|---|
| yaw | Rotate about +Y in degrees before cropping. |
| crop | Six normalized coordinates, min X/Y/Z followed by max X/Y/Z. Triangles with centres outside are removed. This does not cap the cut. |
| island | Minimum triangles per connected component, default 6. Lower it for isolated details. |
| download | Optional pinned Objaverse GLB URL. With `--download`, curl fetches missing public sources. The catalog must also give source, creator and a matching CC BY 4.0 or CC0 1.0 license URL. |

For downloaded models the tool verifies the SHA-256 digest, embedded author, original page and license. This is a consistency check. Review source terms and provide credits for the actual models you distribute. Local projects can supply their own GLBs and omit `download`.

## What the bake does

1. Flatten static node transforms, crop the capture, weld matching positions for topology and remove small disconnected fragments. Preserve source material seams separately.
2. Reduce the welded surface with [meshoptimizer](https://github.com/zeux/meshoptimizer), recalculate area-weighted normals, and unwrap a padded atlas with [xatlas](https://github.com/jpcy/xatlas). The triangle target is a budget request. Topology and error limits can leave more triangles.
3. Project each rasterized atlas sample to the closest source triangle with [libigl](https://libigl.github.io/). Transfer albedo and high-resolution surface normals into the new tangent frame. Preserve available metallic/roughness detail. Otherwise use the catalog estimates. Extrude colors into atlas gutters to reduce mip seams.
4. Make two further index lists targeting 40% and 13% of the near triangles while preserving UV boundaries. Optimize each list for the vertex cache. All three levels share vertices and materials.

Each item produces `ID.bin`, `IDc.jpg` (sRGB color) and `IDs.png` (linear tangent X/Y, roughness, metallic). Import the PNG as straight data. Its alpha channel is metallic. Generate mipmaps when uploading. The converter expects one UV set, opaque surfaces, embedded JPEG/PNG or WebP images and uncompressed triangle primitives. Draco, sparse accessors, separate external files, texture-transform extensions, animated meshes and translucent materials require preprocessing. Missing surfaces, baked shadows and reflections in a photo can remain visible. Inspect thin and open meshes manually.

## Runtime

`rift::scenery::Geometry::load(path)` validates and loads a little-endian SCN2 file. The header contains the four ASCII bytes SCN2, one unsigned 32-bit vertex count, three unsigned 32-bit index counts and three 32-bit floats for dimensions. The following vertices are 48 bytes each, with position XYZ, normal XYZ, tangent XYZW, UV as floats. The three concatenated triangle lists use 16-bit indices. Limit each part to 65,535 vertices. Split oversized inputs or reduce the triangle target before baking again.

Call `level(distance, span, previous, low)` once per instance per frame using distance to the head centre and the longest dimension in metres. Start with previous equal to -1. Use the resulting index range for both eyes, planar reflections and shadows. The two crossover distances scale with object size and use a dead band to keep small head movements from swapping LODs. Keep detail state per persistent object. Reset it when replacing a section.

The separate [silhouette baker](tools/impostor.py) accepts geometry, UVs, a PIL color image and dimensions for a rigid upright object. Bake eight azimuths into one RGBA atlas. `cards(width,height,depth)` returns the corresponding 32 vertices. Use `silhouette` on distant scenery and `azimuth` on the local horizontal eye vector. Draw one quad with indices 0,2,1,1,2,3 and base vertex 4 times the chosen azimuth. Clip the alpha around 0.47. These cards have no interior depth or overhead views. Keep them away from the play area. Use full geometry for silhouettes that matter to navigation or line of fire.

The [engine smoke test](tests/smoke.cpp) exercises selection, hysteresis and projection orientation. Build it with `build.cmd engine-check`.
