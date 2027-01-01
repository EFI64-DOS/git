# Git for EFI64-DOS

This port builds the upstream Git multicall executable and separate
smart HTTP and HTTPS remote helpers. The developer disk installs them under
`/usr/bin`. Git handles repository discovery, revision selection, pack
processing, delta resolution, object verification and worktree updates.
The helper exchanges protocol v2 upload-pack packets with public servers.
HTTPS uses EFI64-DOS's OpenSSL service; HTTP uses the native TCP interface.

## Build

Use the SDK with the Rust linker wrapper, updated TLS headers and the
matching OS build. Place the upstream Git checkout in `git/upstream`.
The build exports commit `b8df996a24bc06948c56486b388fbc1434fcb18b`
to a private work directory. It also uses `zlib/upstream`, the
`gnu/gnulib` POSIX adapters and the HTTP parser in `musl-libc/runtime`.
No host Git or libcurl binary is copied into the guest.

The native Rust bootstrap runs this build automatically. To stage
Git alone from the workspace root, run

```sh
python3 git/build.py --sdk "$PWD/build/rust-sdk" --stage build/git-stage
cmake -S system -B cmake-build-debug -DDEVELOPER_TOOLS_ROOT="$PWD/build/git-stage"
cmake --build cmake-build-debug --target tools-bootdisk -j4
```

The build needs Python 3, host Git, GNU Make, LLVM and lld-link.
Set `LLVM_AR` and `EDOS_CLANG` if the LLVM binaries are installed elsewhere.

## Guest usage

After networking and the system clock are ready, use a writable directory
on EFS. The [smoke script](smoke.sh) also exercises local commits.

```sh
git clone https://github.com/dtolnay/itoa.git
cd itoa
git log -1 --oneline
git fetch origin
git status
```

This build supports anonymous read-only HTTP and HTTPS, including absolute
HTTP redirects. It has no SSH client, authenticated
remote access, push transport, git:// transport or credential prompt.
Git runs single-threaded with foreground maintenance and no default pager.
The helper accepts requests up to 65,535 bytes including headers and
responses up to 8 MiB including framing per exchange. Large ref lists,
packs or EFS path components longer than 55 bytes may prevent a checkout.
Use a persistent disk to keep repositories across reboots.

Upstream Git uses GPL-2.0-only with per-file exceptions. See
`upstream/COPYING`, `upstream/LGPL-2.1` and individual source notices.
The stage includes the upstream Git and zlib notices in
`/usr/share/GIT-LICENSE.txt`.
