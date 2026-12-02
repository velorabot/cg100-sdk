#!/usr/bin/env bash
# ./new-addin.sh <folder> <Name>      e.g. ./new-addin.sh chess Chess
# Makes a new add-in from hello/. Name: at most 8 letters/digits (it is the
# .g3a file name on the calculator).
set -e
cd "$(dirname "$0")"
dir="${1:?usage: ./new-addin.sh <folder> <Name>}"; name="${2:?usage: ./new-addin.sh <folder> <Name>}"
[[ "$name" =~ ^[A-Za-z0-9]{1,8}$ ]] || { echo "Name must be 1-8 letters or digits"; exit 1; }
[ -e "$dir" ] && { echo "$dir already exists"; exit 1; }
mkdir -p "$dir/src" "$dir/assets"
cp hello/src/main.c "$dir/src/main.c"
cp hello/assets/icon-*.png "$dir/assets/"
target=$(echo "$name" | tr 'A-Z' 'a-z')
sed -e "s/project(Hello /project($name /" -e "s/TARGET hello/TARGET $target/" \
    -e "s/\"Hello.g3a\"/\"$name.g3a\"/" -e "s/NAME \"Hello\"/NAME \"$name\"/" \
    -e '/^# The smallest/d' hello/CMakeLists.txt > "$dir/CMakeLists.txt"
sed -i "s/ui_frame(\"Hello\")/ui_frame(\"$name\")/" "$dir/src/main.c"
echo "Made $dir/. Build: ./build.sh $dir    Icons: $dir/assets/icon-*.png (92 x 64)"
