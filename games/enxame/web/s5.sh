#!/bin/sh
# Builds S5 for web, runs it in Node and checks that its world hash is the native one. Runs on the host from the
# repository root; the build and the run happen in the wasm container (inside.sh).
#
#   sh games/enxame/web/s5.sh
#   ENXAME_NATIVE_TRACE=<native trace, relative to the repository root> sh games/enxame/web/s5.sh
set -eu

./spur schema-tool
./spur wasm env ENXAME_NATIVE_TRACE="${ENXAME_NATIVE_TRACE:-}" sh games/enxame/web/inside.sh
