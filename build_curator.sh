#!/usr/bin/env bash
set -euo pipefail

ROOT="/Users/alex/.gemini/antigravity/scratch/r36hd-studio"
CUR="$ROOT/curator-os"
FSRC="$ROOT/frogui-src"
OUT="$ROOT/build"
mkdir -p "$OUT"

TARGET="${1:-both}"

FT_INC="$(brew --prefix freetype)/include/freetype2"
HB_INC="$(brew --prefix harfbuzz)/include/harfbuzz"

build_mac() {
  echo "==> Building Curator OS for macOS ($OUT/frogui_real.dylib)..."
  clang -O2 -shared -fPIC \
    -include "$FSRC/platform_sd.h" \
    -I"$CUR" \
    -I"$FSRC/mac_compat" \
    -I"$FSRC" \
    -I"$FSRC/common" \
    -I"$FSRC/external/SheenBidi" \
    -I"$FSRC/external/SheenBidi/Headers" \
    -I"$FSRC/external/SheenBidi/Source" \
    -I"$FT_INC" \
    -I"$HB_INC" \
    -DPLATFORM_SF3000 -DNDEBUG -D__LIBRETRO__ -DSB_CONFIG_UNITY \
    -Wno-deprecated-declarations -Wno-unused-function -Wno-unused-variable \
    "$CUR/curator_os.c" \
    "$FSRC/font.c" \
    "$FSRC/input.c" \
    "$FSRC/common/i18n.c" \
    "$FSRC/external/SheenBidi/Source/SheenBidi.c" \
    -L"$(brew --prefix freetype)/lib" -lfreetype \
    -L"$(brew --prefix harfbuzz)/lib" -lharfbuzz \
    -lm -lpthread \
    -o "$OUT/frogui_real.dylib"
  ls -lh "$OUT/frogui_real.dylib"
}

build_mips() {
  echo "==> Building Curator OS for R36HD MIPS32r2 ($OUT/frogui_libretro_mips.so)..."
  OBJ="$OUT/mips_obj"
  mkdir -p "$OBJ"
  MIPS_FLAGS=(
    -target mipsel-linux-gnueabihf.2.17
    -mcpu=mips32r2 -mnan=legacy -mfp32 -fPIC -O2
    -ffunction-sections -fdata-sections
    -include "$FSRC/platform_sd.h"
    -I"$CUR"
    -I"$FSRC"
    -I"$FSRC/common"
    -I"$FSRC/external/SheenBidi"
    -I"$FSRC/external/SheenBidi/Headers"
    -I"$FSRC/external/SheenBidi/Source"
    -I"$FSRC/external/harfbuzz/src"
    -I"$FT_INC"
    -DPLATFORM_SF3000 -DNDEBUG -D__LIBRETRO__
    -Wno-unused-function -Wno-unused-variable -Wno-deprecated-declarations -Wno-date-time
  )
  zig cc "${MIPS_FLAGS[@]}" -c "$CUR/curator_os.c" -o "$OBJ/curator_os.o"
  zig cc "${MIPS_FLAGS[@]}" -c "$FSRC/font.c" -o "$OBJ/font.o"
  zig cc "${MIPS_FLAGS[@]}" -c "$FSRC/input.c" -o "$OBJ/input.o"
  zig cc "${MIPS_FLAGS[@]}" -c "$FSRC/common/i18n.c" -o "$OBJ/i18n.o"

  FT_LIB="/Volumes/R36HD/rootfs/usr/lib/libfreetype.so.6"
  [ -f "$FT_LIB" ] || FT_LIB="/Users/alex/.gemini/antigravity/scratch/r36s-gb350-backup/stock-system/rootfs/usr/lib/libfreetype.so.6"

  zig cc -target mipsel-linux-gnueabihf.2.17 -mcpu=mips32r2 -mnan=legacy -mfp32 \
    -shared -fPIC -Wl,--gc-sections -Wl,-s \
    "$OBJ/curator_os.o" "$OBJ/font.o" "$OBJ/input.o" "$OBJ/i18n.o" \
    "$OBJ/SheenBidi.o" "$OBJ/harfbuzz.o" \
    "$FT_LIB" -lm -lpthread -ldl \
    -o "$OUT/frogui_libretro_mips.so"
  ls -lh "$OUT/frogui_libretro_mips.so"
}

if [ "$TARGET" = "mac" ] || [ "$TARGET" = "both" ]; then build_mac; fi
if [ "$TARGET" = "mips" ] || [ "$TARGET" = "both" ]; then build_mips; fi
