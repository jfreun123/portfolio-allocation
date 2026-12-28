#!/bin/sh
# sanitize.sh [KIND...]   KIND is address, undefined or thread, and all three when none is given
cd "$(dirname "$0")/.." || exit 1
for clang in "$HOME"/opt/anaconda3/envs/asan "$HOME"/anaconda3/envs/asan "$HOME"/miniconda3/envs/asan; do
    if [ -x "$clang/bin/clang++" ]; then
        export CXX="$clang/bin/clang++" LDFLAGS="-L$clang/lib -Wl,-rpath,$clang/lib"
        break
    fi
done
shards="$(getconf _NPROCESSORS_ONLN)"
failed=0
if [ $# -eq 0 ]; then
    set -- address undefined thread
fi
kinds="$*"
for kind in $kinds; do
    folder="$PWD/build/sanitize-$kind"
    set -- -S . -B "$folder" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DPORTFOLIO_SANITIZE="$kind"
    if [ -d build/_deps/catch2-src ]; then
        set -- "$@" -DFETCHCONTENT_SOURCE_DIR_CATCH2="$PWD/build/_deps/catch2-src"
    fi
    cmake "$@" >/dev/null && cmake --build "$folder" -j "$shards" --target portfolio_tests >/dev/null || exit 1
    echo "$kind"
    running=""
    for shard in $(seq 0 $((shards - 1))); do
        mkdir -p "$folder/run-$shard"
        TMPDIR="$folder/run-$shard" "$folder/portfolio_tests" --order rand --rng-seed 1 --shard-count "$shards" --shard-index "$shard" \
            >"$folder/run-$shard.txt" 2>&1 &
        running="$running $!"
    done
    shard=0
    for run in $running; do
        if ! wait "$run"; then
            failed=1
            tail -40 "$folder/run-$shard.txt"
        fi
        shard=$((shard + 1))
    done
    grep -h "passed" "$folder"/run-*.txt
done
exit $failed
