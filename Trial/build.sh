#!/bin/bash
# SPDX-License-Identifier: MIT
# Builds the trial for one host: build.sh OFX, AE or FXPLUG
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
host="$1"
json="$(dirname "$root")/AEGrip-Examples/build/_deps/nlohmann_json-src"
[ -d "$json" ] && reuse=(-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON="$json") || reuse=()
cmake -S "$root/Trial" -B "$root/build/$host" -G Ninja -DCMAKE_BUILD_TYPE=Release -DTRIAL_HOST="$host" \
	-DCMAKE_OSX_DEPLOYMENT_TARGET=13.5 -DAEGRIP_AE_SDK="$(dirname "$root")/AEGrip/local/AfterEffectsSDK-2" "${reuse[@]}" > "$root/build/$host-configure.log" 2>&1 \
	|| { tail -30 "$root/build/$host-configure.log"; exit 1; }
nice ninja -C "$root/build/$host" -j 5
