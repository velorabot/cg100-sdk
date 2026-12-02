#!/usr/bin/env bash
# ./build.sh <addin-folder> [extra fxsdk args]     e.g. ./build.sh hello
# Builds <folder>/<Name>.g3a. Set CG100_TOOLCHAIN to your toolchain/ folder
# (default: ~/cgdoom-cg100/toolchain).
set -e
tc="${CG100_TOOLCHAIN:-$HOME/cgdoom-cg100/toolchain}"
[ -x "$tc/bin/fxsdk" ] || { echo "No fxsdk in $tc/bin. Build the toolchain (README.md) or set CG100_TOOLCHAIN."; exit 1; }
export PATH="$tc/bin:$PATH"
cd "$(dirname "$0")/${1:?usage: ./build.sh <addin-folder>}"
shift
fxsdk build-cg "$@"
ls -la *.g3a
