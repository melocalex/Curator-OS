#!/usr/bin/env bash
# scripts/bootstrap.sh — Reproducibly fetch pinned third_party dependencies for Curator OS.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TP="$ROOT/third_party"
mkdir -p "$TP"

clone_pinned() {
  local name="$1"
  local url="$2"
  local rev="$3"
  local dest="$TP/$name"

  if [ ! -d "$dest/.git" ]; then
    echo "==> Cloning $name ($url)..."
    git clone --no-checkout "$url" "$dest"
  fi
  echo "==> Checking out $name @ $rev..."
  git -C "$dest" fetch --depth 1 origin "$rev" 2>/dev/null || git -C "$dest" fetch origin
  git -C "$dest" checkout --detach "$rev"
}

clone_pinned "rcheevos" "https://github.com/RetroAchievements/rcheevos.git" "1376722fa59c223a7e7e79edc978e1c5fb6f74aa"
clone_pinned "esp32-ai" "https://github.com/slvDev/esp32-ai.git" "52ebcbbd905270592c1d415efd1128d04d0fa365"

echo ""
echo "Bootstrap complete!"
echo "  third_party/rcheevos @ $(git -C "$TP/rcheevos" rev-parse --short HEAD)"
echo "  third_party/esp32-ai @ $(git -C "$TP/esp32-ai" rev-parse --short HEAD)"
if [ ! -f "$ROOT/frogui-src/libretro.h" ]; then
  echo ""
  echo "Note: To build frogui_real.dylib / frogui_libretro_mips.so, place the TreeFrogUI SDK"
  echo "headers (libretro.h, font.c, input.c, SheenBidi, HarfBuzz) in $ROOT/frogui-src/."
fi
