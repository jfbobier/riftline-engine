# SPDX-License-Identifier: MIT
"""Rebuild LTC data with Python 3. No network requests are made."""
import hashlib, math, pathlib, re, struct, sys
source = pathlib.Path(sys.argv[1]).read_bytes()
if hashlib.sha256(source).hexdigest() != "21071160163defd419b8f754ab604a8e60c44fcf539bfff9916e0e8e82316c1d":
    raise ValueError("Expected selfshadow/ltc_code 31e5e96, fit/results/ltc.js")
data = bytearray()
for n in (1,2):
    table = re.search(r"var g_ltc_%d = \[([^\]]+)\]" % n,source.decode('ascii'))
    values = [float(f) for f in table[1].split(',') if f.strip()]
    if len(values)!=64*64*4 or not all(map(math.isfinite,values)):
        raise ValueError("Invalid LTC data")
    data.extend(struct.pack('<16384f',*values))
path = pathlib.Path(__file__).resolve().parents[1]/'vendor/radiance/ltc.bin'
path.write_bytes(data)
print(path.name,len(data),hashlib.sha256(data).hexdigest())
