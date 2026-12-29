# SPDX-License-Identifier: MIT
"""Record a verified engine snapshot. Run from a source checkout with Python 3."""
from pathlib import Path
import argparse
import subprocess
import json

def git(tree,*args,lines=""):
    return subprocess.check_output(["git",*args],cwd=tree,text=True,input=lines).splitlines()

def engine(tree):
    files=sorted(git(tree,"ls-files","--cached","--others","--exclude-standard","engine"))
    keys=git(tree,"hash-object","--stdin-paths",lines="\n".join(files)+"\n")
    if not files or len(files)!=len(keys):
        raise RuntimeError("Incomplete engine tree")
    return dict(zip(files,keys))

def main():
    cli=argparse.ArgumentParser()
    cli.add_argument("engine",type=Path,help="Standalone engine checkout")
    cli.add_argument("game",type=Path,help="Game checkout with an engine snapshot")
    args=cli.parse_args()
    e,g=args.engine,args.game
    lock=engine(e)
    other=engine(g)
    if lock!=other:
        diff=[name for name in sorted(lock.keys()|other.keys()) if lock.get(name)!=other.get(name)]
        raise RuntimeError("Engine files differ at "+", ".join(diff))
    api=json.loads((e/"engine/Agent/API.json").read_bytes())
    payload=dict(schemaVersion=1,source="https://github.com/jfbobier/riftline-engine",
                 baseCommit=git(e,"rev-parse","HEAD")[0],sdkRevision=api["revision"],files=lock)
    (g/"engine.lock.json").write_text(json.dumps(payload,indent=2)+"\n",encoding="utf-8")
    print("Matched",len(lock),"engine files",api["revision"])

if __name__=="__main__":
    main()
