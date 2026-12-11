#!/bin/sh
# Builds ChessForge3D.muxapp (a zip) for muOS Archive Manager.
# Usage: scripts/package.sh [build-dir] [stockfish-binary]
set -eu
# Optional pieces below are guarded with [ -f ... ] so a missing file never aborts packaging.
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
BUILD_DIR="${1:-$ROOT/build-rg35xx}"
STOCKFISH="${2:-}"
OUT="$ROOT/out"
STAGE="$OUT/stage/ChessForge3D"

rm -rf "$OUT/stage"
mkdir -p "$STAGE/bin" "$STAGE/saves" "$STAGE/glyph"
cp "$BUILD_DIR/chessforge3d" "$STAGE/bin/chessforge3d"
cp "$ROOT/muos/mux_launch.sh" "$STAGE/mux_launch.sh"
[ -f "$ROOT/muos/glyph/icon.png" ] && cp "$ROOT/muos/glyph/icon.png" "$STAGE/glyph/icon.png"
cp "$ROOT/muos/input.cfg.example" "$STAGE/input.cfg.example"
cp "$ROOT/themes/neon-carbon.cfg" "$STAGE/neon-carbon.cfg.example"
if [ -n "$STOCKFISH" ] && [ -f "$STOCKFISH" ]; then cp "$STOCKFISH" "$STAGE/bin/stockfish"; fi
chmod +x "$STAGE/mux_launch.sh" "$STAGE/bin/"*

(cd "$OUT/stage" && rm -f "$OUT/ChessForge3D.muxapp" && zip -qr "$OUT/ChessForge3D.muxapp" ChessForge3D)
cp "$OUT/ChessForge3D.muxapp" "$OUT/ChessForge3D.zip"
echo "Ready: $OUT/ChessForge3D.muxapp and $OUT/ChessForge3D.zip"
echo "Copy to <SD>/MUOS/ARCHIVE/ and install via Applications -> Archive Manager."



