# SPDX-License-Identifier: MIT
"""Rebuild vendor/native-src.zip from three original, unmodified release ZIPs."""
import zipfile as z, pathlib, hashlib, sys
if len(sys.argv)!=2:
    raise SystemExit("Usage: python pack-dependencies.py directory-containing-jolt-ozz-recast-archives")
p=pathlib.Path(sys.argv[1])
out=pathlib.Path(__file__).resolve().parents[1]/'vendor'
# These SHA-256 values refer to the upstream GitHub tag archives.
expected={
    'jolt':'e98f1c5b3e7227a96e7aef9c7ffc25fb35bb1cfe16c69207442bd4c1a447d924',
    'ozz':'5ce66c94226cb11f360d2cdcef2618dd8238759959a46204af9973e73c5a7d77',
    'recast':'8b50c62177249554b226514b307e6c529934a62b3926822777bf6abb8906a155',
}
for name,checksum in expected.items():
    with open(p/(name+'.zip'),'rb') as archive:
        if hashlib.file_digest(archive,'sha256').hexdigest()!=checksum:
            raise SystemExit('Unexpected archive for '+name)
def include(part,rel):
    if part=='jolt':return rel.startswith('Jolt/')
    if part=='ozz':return rel.startswith(('include/','src/base/','src/animation/runtime/','src/animation/offline/')) and '/tools/' not in rel and rel.endswith(('.h','.inl','.cc'))
    return rel.startswith(('Detour/Include/','Detour/Source/','Recast/Include/','Recast/Source/'))
with z.ZipFile(out/'native-src.zip','w',z.ZIP_DEFLATED,compresslevel=7) as dest:
    for name,license in [('jolt','LICENSE'),('ozz','LICENSE.md'),('recast','License.txt')]:
        zipname=p/(name+'.zip')
        print(name,expected[name])
        with z.ZipFile(zipname) as orig:
            for n in sorted(orig.namelist()):
                rel=n.split('/',1)[1]
                if not rel or n.endswith('/'):continue
                if rel==license:
                    (out/(name+'-LICENSE.txt')).write_bytes(orig.read(n))
                if rel==license or include(name,rel):
                    entry=z.ZipInfo(name+'/'+rel,(2026,1,1,0,0,0))
                    dest.writestr(entry,orig.read(n),z.ZIP_DEFLATED)
    print(len(dest.filelist))
print((out/'native-src.zip').stat().st_size)
