#!/bin/sh
# Builds FxGrip, its AEGrip adapter, and the FxPlug stand-in from the pinned commit into build/fxgrip.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root/build/libraries/FxGrip"
nice xcodebuild -project FxGrip.xcodeproj -target FxGripAEAdapter -target FxPlugStub -configuration Debug -jobs 5 -quiet \
	SYMROOT="$root/build/fxgrip" OBJROOT="$root/build/fxgrip/objects" ONLY_ACTIVE_ARCH=YES ARCHS=arm64 \
	CODE_SIGNING_ALLOWED=NO DEBUG_INFORMATION_FORMAT=dwarf GCC_GENERATE_DEBUGGING_SYMBOLS=NO GCC_OPTIMIZATION_LEVEL=1 build
