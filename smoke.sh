#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-or-later
# Run from a fresh, writable directory on a networked developer disk.
set -e
git --version
mkdir local-git
cd local-git
git init -q
echo hello >message
git add message
git -c user.name=Test -c user.email=test@example.com commit -m initial
git status
git log -1 --oneline
cd ..
git clone https://github.com/dtolnay/itoa.git fetched
cd fetched
git rev-parse HEAD
git fetch origin
git status
test -f Cargo.toml
echo Git smoke passed
