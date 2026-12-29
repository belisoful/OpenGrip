#!/bin/bash
# SPDX-License-Identifier: MIT
# Renders the cases on the hosts that are built, all at once, and compares the frames: run.sh [ofx] [ae] [fxplug]
root="$(cd "$(dirname "$0")/.." && pwd)"
hosts=("$@"); [ $# -eq 0 ] && hosts=(ofx ae fxplug)
out="$root/build/frames"; logs="$root/build/logs"; mkdir -p "$out" "$logs"
# start <log name> <command ...>: one minute at most.
start() { local log="$logs/$1.log"; shift; (perl -e 'alarm 60; exec @ARGV' "$@" > "$log" 2>&1 || echo "exit $?" >> "$log") & }
for file in "$root"/Trial/cases/*.json; do
	name="$(basename "$file" .json)"
	original="$(python3 -c 'import json,sys; o=json.load(open(sys.argv[1])).get("original",{}); print(o.get("library",""), o.get("bundle",""))' "$file")"
	bundle="${original#* }"
	for host in "${hosts[@]}"; do
		rm -rf "${out:?}/$host/$name"
		case "$host" in
		ofx)
			start "ofx-$name" "$root/build/OFX/trial_ofx" "$file" "$root/build/OFX/OG$name.ofx.bundle" "$out/ofx/$name"
			if [ "${original%% *}" = OfxGrip ]; then
				rm -rf "${out:?}/original/$name"
				start "original-$name" "$root/build/OFX/trial_ofx" "$file" "$root/build/OFX/$bundle.ofx.bundle" "$out/original/$name" original
			fi ;;
		ae)
			start "ae-$name" "$root/build/AE/trial_ae" "$file" "$root/build/AE/OG$name.plugin" "$out/ae/$name"
			if [ "${original%% *}" = AEGrip ]; then
				rm -rf "${out:?}/original/$name"
				start "original-$name" "$root/build/AE/trial_ae" "$file" "$root/build/AE/$bundle.plugin" "$out/original/$name" original
			fi ;;
		fxplug) start "fxplug-$name" "$root/build/FXPLUG/trial_fxplug" "$file" "$out/fxplug/$name" ;;
		esac
	done
done
wait
grep -h "cases rendered\|^exit\|case file\|\.json: " "$logs"/*.log
python3 "$root/Trial/tools/compare.py" "$out" --hosts "$(IFS=,; echo "${hosts[*]}")" --json "$root/build/results.json"
