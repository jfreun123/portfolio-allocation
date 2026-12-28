#!/bin/sh
set -e
cd "$(dirname "$0")/.."
for folder in "$HOME"/opt/anaconda3/envs/doxygen/bin "$HOME"/anaconda3/envs/doxygen/bin "$HOME"/miniconda3/envs/doxygen/bin; do
    if [ -d "$folder" ]; then
        PATH="$PATH:$folder"
    fi
done
if ! command -v doxygen >/dev/null; then
    echo "Doxygen is not installed. See README.md." >&2
    exit 1
fi
./scripts/components.py write
mkdir -p build/docs
doxygen docs/Doxyfile
echo "build/docs/html/index.html"
