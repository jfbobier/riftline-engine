# SPDX-License-Identifier: MIT
"""Eight orthographic silhouette views. Each view is a single indexed quad."""
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt
from scenery import texels, sample


def bake(path, positions, triangles, uv, texture, dims, width=320, height=768):
    result = Image.new("RGBA", (4*width, 2*height))
    image = np.array(texture.convert("RGB"))
    pad = 5
    p = positions - [0, dims[1]*.5, 0]
    for j in range(8):
        c, s = np.cos(j*np.pi/4), np.sin(j*np.pi/4)
        span = abs(c)*dims[0] + abs(s)*dims[2]
        screen = np.c_[p @ [c, 0, -s] / span, -p[:, 1]/dims[1]]
        screen = (screen + .5) * [width-2*pad, height-2*pad] + pad
        depth = p @ [s, 0, c]
        z = np.full((height, width), -np.inf)
        rgba = np.zeros((height, width, 4), "B")
        for xy, idx, wt in texels(screen/height, triangles, height):
            u, v = xy.T
            d = (depth[idx] * wt).sum(1)
            np.maximum.at(z, (v, u), d)
            best = d >= z[v, u]
            st = np.einsum("ij,ijk->ik", wt[best], uv[idx[best]])
            rgba[v[best], u[best], :3] = sample(image, st)*255
            rgba[v[best], u[best], 3] = 255
        y, x = distance_transform_edt(rgba[:, :, 3] == 0, return_distances=False, return_indices=True)
        rgba[:, :, :3] = rgba[y, x, :3]
        result.paste(Image.fromarray(rgba), ((j%4)*width, (j//4)*height))
    result.save(path)
