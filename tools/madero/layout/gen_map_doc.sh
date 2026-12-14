#!/bin/sh
# Regenerates the marker tables of docs/MADERO_MAP.md from the real built scene (so the doc cannot drift from editor/EditorMadero.cpp).
# usage: tools/madero/layout/gen_map_doc.sh <build-dir>   (needs the madero_tests target built: cmake --build <dir> --target madero_tests)
set -e
OUT="${2:-/tmp/madero_manifest.md}"
NX_MADERO_MAP_OUT="$OUT" "$1/madero_tests" >/dev/null
echo "wrote $OUT: paste it under '## Marker tables' in docs/MADERO_MAP.md"
