#!/bin/sh
set -e
cd "$(dirname "$0")/.."
tools="$(xcode-select -p)/Library/Developer"
if [ -d "$tools/Frameworks/Testing.framework" ]; then
    set -- -Xswiftc -Xfrontend -Xswiftc -disable-cross-import-overlays -Xswiftc -F -Xswiftc "$tools/Frameworks" -Xlinker -F -Xlinker "$tools/Frameworks" \
        -Xlinker -rpath -Xlinker "$tools/Frameworks" -Xlinker -rpath -Xlinker "$tools/usr/lib" "$@"
fi
swift test "$@"
