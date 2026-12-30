#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Compile Git with its private headers before the SDK headers."""
import os
from pathlib import Path
import sys

sdk = Path("sdk")
clang = os.environ.get("EDOS_CLANG", "/opt/homebrew/opt/llvm/bin/clang")
args = [arg for arg in sys.argv[1:] if not arg.startswith("--target=") and arg not in ("-fPIC", "-fpic")]
os.execvp(clang, [clang, "--target=x86_64-unknown-windows", "-ffreestanding",
                  "-fno-stack-protector", "-mno-stack-arg-probe", "-fshort-wchar",
                  "-mno-red-zone", "-U_WIN32", "-U_WIN64", "-nostdlibinc",
                  "-D__EFI64DOS__=1", "-D__EDOS__=1", "-U_MSC_VER", "-I.", "-Icompat/regex", "-Izlib", "-I", str(sdk / "include"),
                  *args])
