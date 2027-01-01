#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-or-later
"""Build the native Git multicall executable and smart HTTPS remote."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess as sp
import sys
import tempfile

here = Path(__file__).resolve().parent
workspace = here.parent
revision = "b8df996a24bc06948c56486b388fbc1434fcb18b"
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--sdk", type=Path, required=True)
parser.add_argument("--stage", type=Path, required=True)
parser.add_argument("--work", type=Path, default=Path("build/native-git"))
parser.add_argument("-j", type=int, default=4)
args = parser.parse_args()
sdk, stage = args.sdk.resolve(), args.stage.resolve()
os.environ["PATH"] = str(sdk / "bin") + os.pathsep + os.environ["PATH"]
for var in ("C_INCLUDE_PATH","CPATH","CPLUS_INCLUDE_PATH","EDOS_LINK_INPUTS"):
    os.environ.pop(var, None)
ar = os.environ.get("LLVM_AR") or shutil.which("llvm-ar") or "/opt/homebrew/opt/llvm/bin/llvm-ar"
tree = args.work.resolve() / revision
tree.parent.mkdir(parents=True, exist_ok=True)
if not tree.exists():
    with tempfile.TemporaryDirectory(dir=tree.parent) as tmp:
        with sp.Popen(["git","-C",here/"upstream","archive",revision],stdout=sp.PIPE) as git:
            with git.stdout:
                sp.run(["tar","xf","-","-C",tmp], stdin=git.stdout, check=True)
            if git.wait():
                sys.exit("Missing pinned commit in git/upstream")
        Path(tmp).rename(tree)
if (tree/".git").exists():
    sys.exit("Expected private Git export")

def run(*cmd):
    sp.run(cmd, cwd=tree, check=True)

for name, path in [("sdk",sdk),("zlib",workspace/"zlib/upstream")]:
    link = tree/name
    if link.is_symlink() and link.resolve()!=path:
        sys.exit("SDK or zlib changed. Select a fresh --work directory.")
    if not link.exists():
        link.symlink_to(path, target_is_directory=True)
for name in ("config.mak","cc.py","edos.mak"):
    shutil.copy2(here/name,tree/name)
run(sys.executable,here/"port.py",tree)
obj=tree/"edos"
obj.mkdir(exist_ok=True)
sources=[tree/"zlib"/(name+".c") for name in
         "adler32 compress crc32 deflate infback inffast inflate inftrees trees uncompr zutil".split()]
sources.extend([here/"src/compat.c",workspace/"gnu/gnulib/src/posix.c",
                workspace/"gnu/gnulib/src/passwd.c"])
for source in sources:
    run("edos-clang","-Os","-ffunction-sections","-Izlib","-c",source,"-o",obj/(source.stem+".obj"))
run("make","-f","Makefile","-f","edos.mak","uname_S=EFI64DOS","CC=./cc.py",
    "edos_source_dir=.",f"AR={ar}",f"-j{args.j}","edos")
run("edos-clang","-Os","-I",workspace/"musl-libc/runtime","-c",here/"src/remote.c","-o","remote.obj")
run("efi64dos-rust-link","-o","git-remote-https.exe","remote.obj")
run("efi64dos-rust-link","-o","git-remote-http.exe","remote.obj")
bins=stage/"usr/bin"
bins.mkdir(parents=True,exist_ok=True)
for name in ("git.exe","git-remote-https.exe","git-remote-http.exe"):
    shutil.copy2(tree/name,bins/name)
docs=stage/"usr/share"
docs.mkdir(exist_ok=True)
(docs/"GIT-LICENSE.txt").write_bytes(b"\n".join(f.read_bytes() for f in
    [tree/"COPYING",tree/"LGPL-2.1",workspace/"zlib/upstream/LICENSE"]))
