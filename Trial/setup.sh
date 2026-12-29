#!/bin/sh
# Copies the pinned commits of the libraries into build/libraries. It reads the neighbor checkouts and changes nothing there.
# Usage: Trial/setup.sh [<folder with the checkouts>]
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
from=${1:-"$root/.."}
to="$root/build/libraries"
while read -r name commit; do
	stamp="$to/$name/.commit"
	if [ -f "$stamp" ] && [ "$(cat "$stamp")" = "$commit" ]; then
		continue
	fi
	if [ -e "$to/$name" ]; then
		echo "$to/$name holds another commit. Remove it and run this again." >&2
		exit 1
	fi
	mkdir -p "$to/$name"
	git -C "$from/$name" archive "$commit" | tar x -C "$to/$name"
	echo "$commit" >"$stamp"
	echo "$name $commit"
done <"$root/Trial/pins.txt"
