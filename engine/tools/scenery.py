# SPDX-License-Identifier: MIT
"""Turn credited static glTF scans into a three-distance environment pack.

See SCANS.md for the dependency pins and the input coordinate convention.
The Windows game only needs the resulting geometry and paired material maps.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

import igl
import meshoptimizer as mo
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
import xatlas
import rift_gltf as b


def source(row, cache, download):
    if (not 64 <= row["resolution"] <= 4096 or not 1 <= row["triangles"] <= 300000
            or len(row["dimensions"]) != 3 or min(row["dimensions"]) <= 0):
        raise ValueError("Invalid texture size, triangle budget or dimensions")
    path = cache / (row["id"] + ".glb")
    if not path.exists() and download and row.get("download"):
        url = row["download"]
        if not url.startswith("https://huggingface.co/datasets/allenai/objaverse/resolve/"):
            raise ValueError("Expected an Objaverse distribution URL")
        with tempfile.TemporaryDirectory(dir=cache) as folder:
            tmp = Path(folder) / "download"
            subprocess.run(["curl", "-fLsS", "--proto", "=https", "--retry", "2",
                            "--max-time", "240", url, "-o", tmp], check=True)
            verify(tmp, row)
            tmp.replace(path)
    verify(path, row)
    g = b.Glb(path)
    attrs = g.g["asset"].get("extras", {})
    if row.get("download"):
        licenses = {"https://creativecommons.org/licenses/by/4.0/": "CC-BY-4.0 ",
                    "https://creativecommons.org/publicdomain/zero/1.0/": "CC0-1.0 "}
        if (row["license"] not in licenses or attrs.get("source") != row["source"]
                or not attrs.get("license", "").startswith(licenses[row["license"]])
                or not attrs.get("author") or attrs["author"] not in row["creator"]):
            raise ValueError(f"Check credit and license for {path}")
    # Some photogrammetry exports include camera paths or line segments.
    for mesh in g.g["meshes"]:
        mesh["primitives"] = [a for a in mesh["primitives"] if a.get("mode", 4) == 4]
    return g


def verify(path, row):
    if hashlib.sha256(path.read_bytes()).hexdigest() != row["sha256"]:
        raise ValueError(f"Source digest mismatch for {path}")


def clean(g, row):
    xyz, normals, coords, faces, slots = [], [], [], [], []
    total = 0
    for node, data, triangles, material in g.parts():
        mat = g.bind[node]
        xyz.append(b.xf(mat, data["POSITION"]))
        normals.append(b.unit(data["NORMAL"] @ np.linalg.inv(mat[:3, :3])))
        coords.append(data["TEXCOORD_0"])
        faces.append(triangles.astype(np.int64) + total)
        slots.append(np.full(len(triangles), material))
        total += len(xyz[-1])
    p, n, uv = map(np.vstack, (xyz, normals, coords))
    f, mats = np.vstack(faces), np.concatenate(slots)
    rot = b.rot(1, np.deg2rad(row.get("yaw", 0)))
    p, n = p @ rot.T, n @ rot.T
    lo, hi = np.array(row.get("crop", [0, 0, 0, 1, 1, 1])).reshape(2, 3)
    span = np.ptp(p, axis=0)
    q = (p - p.min(0)) / span
    # Triangle-centre crop removes the scanned pavement and museum plinths.
    mid = q[f].mean(1)
    keep = ((mid >= lo) & (mid <= hi)).all(1)
    f, mats = f[keep], mats[keep]
    # Weld only for topology. Source corners retain their UVs and materials.
    welded, remap = np.unique(np.round(q, 6), axis=0, return_inverse=True)
    tri = q[f]
    valid = b.norm(np.cross(tri[:, 1]-tri[:, 0], tri[:, 2]-tri[:, 0])) > 1e-12
    f, mats = f[valid], mats[valid]
    wf = remap[f]
    edges = coo_matrix((np.ones(wf.size, np.uint8), (wf.ravel(), wf[:, [1, 2, 0]].ravel())),
                       shape=(len(welded), len(welded)))
    _, labels = connected_components(edges, directed=False)
    component = labels[wf[:, 0]]
    keep = np.bincount(component)[component] >= row.get("island", 6)
    f, mats = f[keep], mats[keep]
    used, wf = np.unique(remap[f], return_inverse=True)
    ref = welded[used]
    dims = np.asarray(row["dimensions"])
    scale = dims / np.ptp(ref, axis=0)
    base = dims * [.5, 0, .5]
    p = (q - ref.min(0)) * scale - base
    n = b.unit(n * span / scale)
    return (p, n, uv, f, mats), (ref - ref.min(0)) * scale - base, wf.astype("I"), sum(len(i) for i in faces)


def reduce(p, idx, target, error):
    idx = np.ascontiguousarray(idx, dtype="I").ravel()
    if len(idx) <= target * 3:
        return idx.reshape(-1, 3)
    temp = np.empty_like(idx)
    count = mo.simplify(temp, idx, np.ascontiguousarray(p, dtype="f"),
                        target_index_count=target * 3, target_error=error, options=mo.SIMPLIFY_PRUNE)
    if count < 3:
        raise ValueError("Simplification removed every triangle")
    return temp[:count].reshape(-1, 3)


def unwrap(p, idx, row):
    f = reduce(p, idx, row["triangles"], .04)
    used, f = np.unique(f, return_inverse=True)
    p, f = p[used], f.astype("I")
    # Smooth scan normals on the welded mesh before splitting chart seams.
    a, c, d = p[f].transpose(1, 0, 2)
    face_n = np.cross(c-a, d-a)
    valid = b.norm(face_n) > 1.e-12
    f = f[valid]
    n = np.zeros_like(p)
    for i in range(3):
        np.add.at(n, f[:, i], face_n[valid])
    n = b.unit(n)
    atlas = xatlas.Atlas()
    atlas.add_mesh(p.astype("f"), f)
    pack = xatlas.PackOptions()
    pack.resolution = row["resolution"]
    pack.padding = 4
    chart = xatlas.ChartOptions()
    chart.max_iterations = 1
    atlas.generate(chart, pack)
    ids, idx, uv = atlas[0]
    p, n = p[ids], n[ids]
    n = np.where((b.norm(n) < .5)[:, None], [0, 1, 0], n)
    uv = uv.astype(float)
    return p, n, uv, idx, b.tangent(p, n, uv, idx)


def texels(uv, f, size):
    # Bounded batches of triangle bounding boxes in the new atlas.
    corners = uv[f] * size - .5
    low = np.maximum(0, np.ceil(corners.min(1)).astype(int))
    extent = np.maximum(0, np.minimum(size, np.floor(corners.max(1)).astype(int) + 1) - low)
    lengths = extent.prod(1)
    offsets = np.r_[0, lengths.cumsum()]
    starts = 0
    while starts < offsets[-1]:
        j = np.arange(starts, min(offsets[-1], starts + 131072))
        starts += len(j)
        face = np.searchsorted(offsets, j, side="right") - 1
        r, w = j - offsets[face], extent[face, 0]
        xy = low[face] + np.c_[r % w, r // w]
        a, b1, c = corners[face].transpose(1, 0, 2)
        def det(x, y):
            return x[:, 0] * y[:, 1] - x[:, 1] * y[:, 0]
        denom = det(b1-a, c-a)
        valid = np.abs(denom) > 1.e-12
        denom = np.where(valid, denom, 1.)
        u = det(xy-a, c-a) / denom
        v = det(b1-a, xy-a) / denom
        inside = valid & (u >= 0) & (v >= 0) & (u + v <= 1)
        if inside.any():
            yield xy[inside], f[face[inside]], np.c_[1-u-v, u, v][inside]


def frames(n, t):
    n = b.unit(n)
    x = b.unit(t[:, :3] - n * np.sum(n * t[:, :3], axis=1)[:, None])
    return x, np.cross(n, x) * np.sign(t[:, 3:]), n


def sample(img, uv):
    # Wrapped bilinear sampling in glTF image coordinates.
    h, w = img.shape[:2]
    q = uv * [w, h] - .5
    i, j = np.floor(q).astype(int).T
    u, v = (q - np.floor(q)).T[:, :, None]
    def line(y):
        return img[y % h, i % w] * (1-u) + img[y % h, (i+1) % w] * u
    return (line(j) * (1-v) + line(j+1) * v) / 255.


def materials(g):
    def read(tex):
        return np.array(g.image(tex["index"]).convert("RGB")) if tex else None
    result = {}
    for k, m in enumerate(g.g["materials"]):
        props = m.get("pbrMetallicRoughness", {})
        spec = m.get("extensions", {}).get("KHR_materials_pbrSpecularGlossiness", {})
        color = props.get("baseColorTexture", spec.get("diffuseTexture"))
        result[k] = read(color), read(m.get("normalTexture")), read(props.get("metallicRoughnessTexture"))
    return result


def reproject(g, row, src, low, target):
    p, n, uv, f, t = low
    hi, normals, coords, faces, mats = src
    textures = materials(g)
    tangents = b.tangent(hi, normals, coords, faces) if any(x[1] is not None for x in textures.values()) else None
    tree = igl.AABB()
    tree.init(hi, faces)
    res = row["resolution"]
    out = np.zeros((res, res, 7), dtype="B")
    empty = np.ones((res, res), bool)

    def mix(arr, idx, weights):
        return np.einsum("ij,ijk->ik", weights, arr[idx])

    for xy, idx, wt in texels(uv, f, res):
        point = mix(p, idx, wt)
        _, face, closest = tree.squared_distance(hi, faces, point)
        src_idx = faces[face]
        a, c, d = (hi[src_idx[:, i]] for i in range(3))
        w = igl.barycentric_coordinates(closest, a, c, d)
        w[~np.isfinite(w).all(1)] = [1, 0, 0]
        src_uv = mix(coords, src_idx, w)
        hn = b.unit(mix(normals, src_idx, w))
        out_color = np.zeros_like(hn)
        x, y, z = frames(mix(n, idx, wt), mix(t, idx, wt))
        orm = np.tile([row["roughness"], row["metal"]], (len(xy), 1))
        slots = mats[face]
        for k in np.unique(slots):
            mask = slots == k
            color, normal, rm = textures[k]
            if color is None:
                raise ValueError(f"Missing albedo in material {k}")
            st = src_uv[mask]
            out_color[mask] = sample(color, st)
            if normal is not None:
                tx, ty, tz = frames(hn[mask], mix(tangents, src_idx[mask], w[mask]))
                nx, ny, nz = (sample(normal, st) * 2 - 1).T[:, :, None]
                hn[mask] = b.unit(tx*nx + ty*ny + tz*nz)
            if rm is not None:
                orm[mask] = sample(rm, st)[:, 1:]
        # Preserve high-res normal detail in the simplified tangent frame.
        # Reject normals picked up from the reverse side of thin sheets.
        facing = np.sum(hn*z, axis=1)
        normal_xy = np.c_[np.sum(hn*x, axis=1), np.sum(hn*y, axis=1)]
        normal_xy *= np.clip(facing[:, None]*2, 0, 1)
        albedo = out_color * row["gain"]
        orm[:, 0] += .12 * (.48 - out_color.mean(1))
        u, v = xy.T
        out[v, u] = np.clip(np.c_[albedo, .5 + .5*normal_xy, orm]*255+.5, 0, 255)
        empty[v, u] = False
    if empty.all():
        raise ValueError("Empty atlas")
    # Extrude charts, so mipmaps never average with black gutters.
    iy, ix = distance_transform_edt(empty, return_distances=False, return_indices=True)
    out = out[iy, ix]
    Image.fromarray(out[:, :, :3]).save(target / (row["id"]+"c.jpg"), quality=95, subsampling=0)
    Image.fromarray(out[:, :, 3:]).save(target / (row["id"]+"s.png"), compress_level=3)


def save(row, low, folder, source_faces):
    p, n, uv, idx, t = low
    vertex = np.c_[p, n, t, uv].astype("<f4")
    if not 0 < len(p) < 65536 or not np.isfinite(vertex).all():
        raise ValueError(f"Invalid vertex count or data for {row['id']} ({len(p)})")
    middle = reduce(p, idx, int(len(idx)*.40), .012)
    far = reduce(p, middle, int(len(idx)*.13), .052)
    stages = []
    for level in [idx, middle, far]:
        dst = np.empty(level.size, "I")
        mo.optimize_vertex_cache(dst, level.flatten(), vertex_count=len(p))
        if dst.max() >= len(p):
            raise ValueError("Bad index")
        stages.append(dst.astype("<u2"))
    counts = [len(x)//3 for x in stages]
    print(row["id"], source_faces, "->", counts, len(p), "vertices", flush=True)
    with (folder / (row["id"]+".bin")).open("wb") as fp:
        fp.write(struct.pack("<4s4I3f", b"SCN2", len(p), *(len(x) for x in stages), *row["dimensions"]))
        fp.write(vertex.tobytes())
        for indices in stages:
            fp.write(indices.tobytes())


def check(row, folder):
    name = row["id"]
    with (folder / (name+".bin")).open("rb") as f:
        magic, n, a, c, d, *size = struct.unpack("<4s4I3f", f.read(32))
        if (magic != b"SCN2" or not 3 <= n <= 65535 or not 900000 >= a >= c >= d >= 3
                or any(x % 3 for x in [a, c, d]) or not np.allclose(size, row["dimensions"])):
            raise ValueError(f"Invalid SCN2 header for {name}")
        v = np.fromfile(f, "<f4", n*12).reshape(-1, 12)
        indices = np.fromfile(f, "<u2", a+c+d)
        if (len(v) != n or not np.isfinite(v).all() or len(indices) != a+c+d or f.read(1)
                or indices.max() >= n or (np.abs(v[:, :3]) > np.array(size)+.001).any()
                or not np.allclose(b.norm(v[:, 3:6]), 1, atol=.01)
                or not np.allclose(b.norm(v[:, 6:9]), 1, atol=.01)
                or v[:, 10:].min() < -.001 or v[:, 10:].max() > 1.001):
            raise ValueError(f"Invalid SCN2 data for {name}")
    for suffix, mode in [("c.jpg", "RGB"), ("s.png", "RGBA")]:
        with Image.open(folder / (name+suffix)) as image:
            if image.size != (row["resolution"],)*2 or image.mode != mode:
                raise ValueError(f"Unexpected size or channels for {name+suffix}")
            image.load()
    return np.array([a, c, d])//3


def main(default_manifest=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cache", type=Path)
    parser.add_argument("--download", action="store_true")
    parser.add_argument("--manifest", type=Path, default=default_manifest, required=default_manifest is None)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--only", nargs="+")
    parser.add_argument("--check", action="store_true", help="validate the baked files without reading source models")
    args = parser.parse_args()
    args.output = args.output or args.manifest.parent
    if not args.check:
        args.cache.mkdir(exist_ok=True, parents=True)
    args.output.mkdir(exist_ok=True, parents=True)
    catalog = json.loads(args.manifest.read_text(encoding="utf8"))
    names = [r["id"] for r in catalog]
    if len(names) != len(set(s.casefold() for s in names)) or any(not s.isascii() or not s.isidentifier() for s in names):
        parser.error("IDs must be unique ASCII identifiers")
    if args.only and set(args.only) - {x["id"] for x in catalog}:
        parser.error("Unknown scan ID")
    totals = np.zeros(3, dtype=np.int64)
    for row in catalog:
        if args.only and row["id"] not in args.only:
            continue
        if args.check:
            totals += check(row, args.output)
            continue
        print("Baking", row["id"], flush=True)
        g = source(row, args.cache, args.download)
        src, p, idx, total = clean(g, row)
        low = unwrap(p, idx, row)
        with tempfile.TemporaryDirectory(dir=args.output) as tmp:
            save(row, low, Path(tmp), total)
            reproject(g, row, src, low, Path(tmp))
            totals += check(row, Path(tmp))
            for file in Path(tmp).iterdir():
                file.replace(args.output/file.name)
    print("Verified triangles per LOD", *totals)


if __name__ == "__main__":
    main()
