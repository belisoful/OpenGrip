#!/bin/sh
# Copies the pinned commits of the host libraries into build/libraries. It reads the neighbor checkouts and changes
# nothing there.
# Usage: tools/get-libraries.sh [<folder with the checkouts>]
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
from=${1:-"$root/.."}
while read -r name commit; do
	to="$root/build/libraries/$name-$commit"
	if [ -f "$to/.complete" ]; then
		continue
	fi
	mkdir -p "$to"
	git -C "$from/$name" archive "$commit" | tar x -C "$to"
	touch "$to/.complete"
	echo "$name $commit"
done <"$root/libraries.txt"
