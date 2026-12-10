#!/usr/bin/env bash
set -euo pipefail

ROOT="/Users/alex/.gemini/antigravity/scratch/r36hd-studio"
SRC="$ROOT/frogui-src"
OUT="$ROOT/build"
mkdir -p "$OUT"

TARGET="${1:-mac}"

SRCS=(
  "$SRC/frogui_libretro.c"
  "$SRC/render.c"
  "$SRC/render_theme.c"
  "$SRC/font.c"
  "$SRC/recent_games.c"
  "$SRC/theme.c"
  "$SRC/theme_profile.c"
  "$SRC/favorites.c"
  "$SRC/banner.c"
  "$SRC/backlight.c"
  "$SRC/input.c"
  "$SRC/screenshot.c"
  "$SRC/core_override.c"
  "$SRC/ext_filter.c"
  "$SRC/common/i18n.c"
)

FT_INC="$(brew --prefix freetype)/include/freetype2"
HB_INC="$(brew --prefix harfbuzz)/include/harfbuzz"

if [ "$TARGET" = "mac" ]; then
  echo "==> Building FrogUI+ for macOS ($OUT/frogui_real.dylib)..."
  clang -O2 -shared -fPIC \
    -include "$SRC/platform_sd.h" \
    -I"$SRC/mac_compat" \
    -I"$SRC" \
    -I"$SRC/common" \
    -I"$SRC/external/SheenBidi" \
    -I"$SRC/external/SheenBidi/Headers" \
    -I"$SRC/external/SheenBidi/Source" \
    -I"$FT_INC" \
    -I"$HB_INC" \
    -DPLATFORM_SF3000 -DNDEBUG -D__LIBRETRO__ -DSB_CONFIG_UNITY \
    -Wno-deprecated-declarations -Wno-unused-function -Wno-unused-variable \
    "${SRCS[@]}" \
    "$SRC/external/SheenBidi/Source/SheenBidi.c" \
    -L"$(brew --prefix freetype)/lib" -lfreetype \
    -L"$(brew --prefix harfbuzz)/lib" -lharfbuzz \
    -lm -lpthread \
    -o "$OUT/frogui_real.dylib"
  ls -lh "$OUT/frogui_real.dylib"
elif [ "$TARGET" = "mips" ]; then
  echo "==> Building FrogUI+ for R36HD MIPS32r2 ($OUT/frogui_libretro_mips.so)..."
  OBJ="$OUT/mips_obj"
  mkdir -p "$OBJ"
  MIPS_FLAGS=(
    -target mipsel-linux-gnueabihf.2.17
    -mcpu=mips32r2 -mnan=legacy -mfp32 -fPIC -O2
    -ffunction-sections -fdata-sections
    -include "$SRC/platform_sd.h"
    -I"$SRC"
    -I"$SRC/common"
    -I"$SRC/external/SheenBidi"
    -I"$SRC/external/SheenBidi/Headers"
    -I"$SRC/external/SheenBidi/Source"
    -I"$SRC/external/harfbuzz/src"
    -I"$FT_INC"
    -DPLATFORM_SF3000 -DNDEBUG -D__LIBRETRO__
    -Wno-unused-function -Wno-unused-variable -Wno-deprecated-declarations -Wno-date-time
  )
  OBJS=()
  for f in "${SRCS[@]}"; do
    base="$(basename "$f" .c)"
    o="$OBJ/${base}.o"
    zig cc "${MIPS_FLAGS[@]}" -c "$f" -o "$o"
    OBJS+=("$o")
  done
  # SheenBidi (cached if already built)
  SB_O="$OBJ/SheenBidi.o"
  if [ ! -f "$SB_O" ]; then
    echo "    Compiling SheenBidi (MIPS32r2)..."
    zig cc "${MIPS_FLAGS[@]}" -DSB_CONFIG_UNITY -w -c "$SRC/external/SheenBidi/Source/SheenBidi.c" -o "$SB_O"
  fi
  OBJS+=("$SB_O")
  # HarfBuzz (cached if already built)
  HB_O="$OBJ/harfbuzz.o"
  if [ ! -f "$HB_O" ]; then
    echo "    Compiling HarfBuzz (MIPS32r2)..."
    zig c++ "${MIPS_FLAGS[@]}" -Os -fno-exceptions -fno-rtti \
      -DHB_MINI -DHB_LEAN -DHB_NO_CDECL -DHB_NO_SETLOCALE \
      -DHB_NO_OT_FONT -DHB_NO_FALLBACK_SHAPE -DHAVE_FREETYPE -w \
      -c "$SRC/external/harfbuzz/src/harfbuzz.cc" -o "$HB_O"
  fi
  OBJS+=("$HB_O")

  FT_LIB="/Volumes/R36HD/rootfs/usr/lib/libfreetype.so.6"
  [ -f "$FT_LIB" ] || FT_LIB="/Users/alex/.gemini/antigravity/scratch/r36s-gb350-backup/stock-system/rootfs/usr/lib/libfreetype.so.6"

  echo "    Linking MIPS32r2 shared library..."
  zig cc -target mipsel-linux-gnueabihf.2.17 -mcpu=mips32r2 -mnan=legacy -mfp32 \
    -shared -fPIC -Wl,--gc-sections -Wl,-s \
    "${OBJS[@]}" \
    "$FT_LIB" -lm -lpthread -ldl \
    -o "$OUT/frogui_libretro_mips.so"
  ls -lh "$OUT/frogui_libretro_mips.so"
else
  echo "Usage: $0 [mac|mips]" >&2
  exit 1
fi
