#!/bin/bash
# Checks that "whai train-corpus" without options still runs the original dreaming algorithm of commit 941db8a.
#
# The reference is the code of 941db8a plus only the determinism fix of commit edce2f4 (candidates sorted by score
# and cluster ids, fixed compare direction). Without that fix the original gives different clusters on every run,
# so no comparison would be possible. Both builds train the same corpus with tools_original_dump.cpp and print all
# clusters (signature, content, successors, sources). The outputs must be identical.
#
# usage: tools_original_check.sh <corpus directory> [work directory]
set -euo pipefail
corpus=${1:?corpus directory}
work=${2:-$(mktemp -d)}
repo=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$work/legacy"

git -C "$repo" archive 941db8a include | tar -x -C "$work/legacy"
git -C "$repo" diff 941db8a edce2f4 -- include/brainlevel.hpp | (cd "$work/legacy" && patch -s -p1)

flags="-std=c++17 -O3 -march=native -fopenmp -w"
g++ $flags -I"$work/legacy/include" -o "$work/dump_original" "$repo/tools_original_dump.cpp"
g++ $flags -I"$repo/include" -o "$work/dump_current" "$repo/tools_original_dump.cpp"

"$work/dump_original" "$corpus" > "$work/original.txt"
"$work/dump_current" "$corpus" > "$work/current.txt"

echo "clusters per level (original | current):"
paste <(grep '^L' "$work/original.txt") <(grep '^L' "$work/current.txt")
if cmp -s "$work/original.txt" "$work/current.txt"; then
	echo "IDENTICAL ($(wc -l < "$work/original.txt") lines)"
else
	echo "DIFFERENT, see $work/original.txt and $work/current.txt"
	diff "$work/original.txt" "$work/current.txt" | cut -c1-200 | head -20
	exit 1
fi
