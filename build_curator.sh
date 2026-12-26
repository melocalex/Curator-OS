#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
CUR="$ROOT/curator-os"
FSRC="$ROOT/frogui-src"
OUT="$ROOT/build"
mkdir -p "$OUT"

TARGET="${1:-both}"
tools=(brew python3)
[[ "$TARGET" == mips ]] || tools+=(clang sdl2-config)
[[ "$TARGET" == mac ]] || tools+=(zig)
for tool in "${tools[@]}"; do
  command -v "$tool" >/dev/null || { echo "Missing $tool" >&2; exit 1; }
done
test -f "$FSRC/platform_sd.h" || { echo "Missing frogui-src" >&2; exit 1; }
PYTHONPATH="$OUT/world-deps:${PYTHONPATH:-}" python3 -c 'import PIL'


PYTHONPATH="$OUT/world-deps:${PYTHONPATH:-}" python3 "$ROOT/curator-world/build.py"
FT_INC="$(brew --prefix freetype)/include/freetype2"
HB_INC="$(brew --prefix harfbuzz)/include/harfbuzz"

build_mac() {
  echo "==> Building Curator OS for macOS ($OUT/frogui_real.dylib)..."
  # Build the external unity source once with its own warning defaults.
  clang -O2 -fPIC -DSB_CONFIG_UNITY -I"$FSRC/external/SheenBidi" \
    -I"$FSRC/external/SheenBidi/Headers" -I"$FSRC/external/SheenBidi/Source" \
    -c "$FSRC/external/SheenBidi/Source/SheenBidi.c" -o "$OUT/SheenBidi-mac.o"
  build_mac_ui "$OUT/frogui_real.dylib"
  local preview_sd="$OUT/world-sd"
  local studio
  studio="$(dirname "$(cd "$FSRC" && pwd -P)")"
  mkdir -p "$preview_sd/frogui/curator"
  cp "$OUT/curator_world.cwp" "$preview_sd/frogui/curator/"
  build_mac_ui "$OUT/world-ui.dylib" -DCW_PREVIEW -DFROG_PLATFORM_SD_H "-DSD_ROOT=\"$preview_sd\""
  clang -O2 -I"$FSRC" -I"$FSRC/common" -I"$CUR" $(sdl2-config --cflags) \
    "-DCW_RUNNER=\"$studio/build/libcurator_ra_runner.dylib\"" \
    "-DCW_CORES_DIR=\"$studio/cache/ra_cores_macos\"" \
    "-DCW_GAMES_DIR=\"$OUT/world3/games\"" \
    "$ROOT/curator-world/preview.c" "$OUT/world-ui.dylib" $(sdl2-config --libs) -o "$OUT/world-preview"
  build_mac_proxy
}

build_mac_ui() {
  local target="$1"
  shift
  clang -O2 -shared -fPIC "$@" \
    -include "$FSRC/platform_sd.h" \
    -I"$CUR" \
    -I"$ROOT/tools" \
    -I"$ROOT/third_party/esp32-ai/runtime" \
    -I"$FSRC/mac_compat" \
    -I"$FSRC" \
    -I"$FSRC/common" \
    -I"$FSRC/external/SheenBidi" \
    -I"$FSRC/external/SheenBidi/Headers" \
    -I"$FSRC/external/SheenBidi/Source" \
    -I"$FT_INC" \
    -I"$HB_INC" \
    -DPLATFORM_SF3000 -DNDEBUG -D__LIBRETRO__ -DSB_CONFIG_UNITY \
    -Wunused-function -Wunused-variable -Wno-deprecated-declarations \
    "$CUR/curator_os.c" \
    "$FSRC/font.c" \
    "$FSRC/input.c" \
    "$FSRC/common/i18n.c" \
    "$OUT/SheenBidi-mac.o" \
    -L"$(brew --prefix freetype)/lib" -lfreetype \
    -L"$(brew --prefix harfbuzz)/lib" -lharfbuzz \
    -lm -lpthread \
    -o "$target"
  ls -lh "$target"
}

build_mac_proxy() {

  if [ -d "$ROOT/third_party/rcheevos/src" ]; then
    echo "==> Building Curator RA Proxy Core for macOS ($OUT/curator_ra_proxy_libretro.dylib)..."
    clang -O2 -shared -fPIC \
      -I"$ROOT/third_party/rcheevos/include" -I"$ROOT/third_party/rcheevos/src/libretro" \
      -I"$ROOT/third_party/esp32-ai/runtime" -I"$ROOT/tools" -I"$FSRC" \
      -DRC_CLIENT_SUPPORTS_HASH \
      "$ROOT/tools/curator_ra_proxy.c" \
      "$ROOT"/third_party/rcheevos/src/api/*.c \
      "$ROOT"/third_party/rcheevos/src/client/*.c \
      "$ROOT"/third_party/rcheevos/src/hash/*.c \
      "$ROOT"/third_party/rcheevos/src/libretro/rc_libretro.c \
      "$ROOT"/third_party/rcheevos/src/runtime/*.c \
      "$ROOT"/third_party/rcheevos/src/util/*.c \
      -lm -lpthread \
      -o "$OUT/curator_ra_proxy_libretro.dylib"
    ls -lh "$OUT/curator_ra_proxy_libretro.dylib"
  fi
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
    -I"$ROOT/tools"
    -I"$ROOT/third_party/esp32-ai/runtime"
    -I"$FSRC"
    -I"$FSRC/common"
    -I"$FSRC/external/SheenBidi"
    -I"$FSRC/external/SheenBidi/Headers"
    -I"$FSRC/external/SheenBidi/Source"
    -I"$FSRC/external/harfbuzz/src"
    -I"$FT_INC"
    -DPLATFORM_SF3000 -DNDEBUG -D__LIBRETRO__
    -Wunused-function -Wunused-variable -Wno-deprecated-declarations -Wno-date-time
  )
  zig cc "${MIPS_FLAGS[@]}" -Os -c "$CUR/curator_os.c" -o "$OBJ/curator_os.o"
  zig cc "${MIPS_FLAGS[@]}" -c "$FSRC/font.c" -o "$OBJ/font.o"
  zig cc "${MIPS_FLAGS[@]}" -c "$FSRC/input.c" -o "$OBJ/input.o"
  zig cc "${MIPS_FLAGS[@]}" -c "$FSRC/common/i18n.c" -o "$OBJ/i18n.o"

  # SheenBidi (cached if already built)
  if [ ! -f "$OBJ/SheenBidi.o" ]; then
    zig cc "${MIPS_FLAGS[@]}" -DSB_CONFIG_UNITY -w -c "$FSRC/external/SheenBidi/Source/SheenBidi.c" -o "$OBJ/SheenBidi.o"
  fi
  # HarfBuzz (MUST compile with -DHB_NO_MT so zero libc++ std::mutex symbols leak into MIPS .so!)
  if [ ! -f "$OBJ/harfbuzz.o" ]; then
    zig c++ "${MIPS_FLAGS[@]}" -Os -fno-exceptions -fno-rtti \
      -DHB_MINI -DHB_LEAN -DHB_NO_MT -DHB_NO_CDECL -DHB_NO_SETLOCALE \
      -DHB_NO_OT_FONT -DHB_NO_FALLBACK_SHAPE -DHAVE_FREETYPE -w \
      -c "$FSRC/external/harfbuzz/src/harfbuzz.cc" -o "$OBJ/harfbuzz.o"
  fi

  FT_LIB="${CURATOR_FT_LIB:-/Volumes/R36HD/rootfs/usr/lib/libfreetype.so.6}"
  [ -f "$FT_LIB" ] || FT_LIB="$(dirname "$ROOT")/r36s-gb350-backup/stock-system/rootfs/usr/lib/libfreetype.so.6"

  zig cc -target mipsel-linux-gnueabihf.2.17 -mcpu=mips32r2 -mnan=legacy -mfp32 \
    -shared -fPIC -Wl,--gc-sections -Wl,-s \
    "$OBJ/curator_os.o" "$OBJ/font.o" "$OBJ/input.o" "$OBJ/i18n.o" \
    "$OBJ/SheenBidi.o" "$OBJ/harfbuzz.o" \
    "$FT_LIB" -lm -lpthread -ldl \
    -o "$OUT/frogui_libretro_mips.so"
  # Safety gate: reject any libc++/libstdc++ symbol in the linked MIPS .so!
  if strings "$OUT/frogui_libretro_mips.so" | grep -qE '^_ZNSt3__1|^_ZSt20__throw'; then
    echo "FATAL: C++ stdlib symbol leaked into $OUT/frogui_libretro_mips.so (rebuild harfbuzz.o with -DHB_NO_MT)!" >&2
    exit 1
  fi
  ls -lh "$OUT/frogui_libretro_mips.so"

  echo "==> Building Curator USB Live Bridge for R36HD MIPS32r2 ($OUT/curator_usb_bridge_mips)..."
  zig cc -target mipsel-linux-gnueabihf.2.17 -mcpu=mips32r2 -mnan=legacy -mfp32 \
    -O2 -Wl,-s -I"$CUR" \
    "$ROOT/tools/curator_usb_bridge.c" \
    -o "$OUT/curator_usb_bridge_mips"
  ls -lh "$OUT/curator_usb_bridge_mips"

  echo "==> Building Curator Hardware Power-Off Utility for R36HD MIPS32r2 ($OUT/curator_poweroff_mips)..."
  zig cc -target mipsel-linux-gnueabihf.2.17 -mcpu=mips32r2 -mnan=legacy -mfp32 \
    -O2 -Wl,-s \
    "$ROOT/tools/curator_poweroff.c" \
    -o "$OUT/curator_poweroff_mips"
  ls -lh "$OUT/curator_poweroff_mips"

  echo "==> Building Curator Direct USB-C Mac Kernel Module ($OUT/curator_mac_usb.ko)..."
  zig cc -target mipsel-freestanding-none \
    -mcpu=mips32r2 -mnan=legacy -msoft-float \
    -fno-pic -fno-PIE -mlong-calls -fno-sanitize=undefined -fno-stack-protector \
    -g0 -O0 -ffreestanding -nostdlib -Wall -Wextra \
    -c "$ROOT/tools/curator_mac_usb.c" \
    -o "$OUT/curator_mac_usb.ko"
  # Safety gate: verify ZERO $gp ($28) touches (Linux MIPS current_thread_info!) & ZERO external R_MIPS_26!
  python3 - "$OUT/curator_mac_usb.ko" <<'PYEOF'
import struct, sys
d = open(sys.argv[1], "rb").read()
e_shoff = struct.unpack_from("<I", d, 32)[0]
e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<HHH", d, 46)
secs = [struct.unpack_from("<10I", d, e_shoff + i*e_shentsize) for i in range(e_shnum)]
shstr = d[secs[e_shstrndx][4]:secs[e_shstrndx][4]+secs[e_shstrndx][5]]
def sname(idx): return shstr[idx:shstr.index(b'\x00', idx)].decode()
text_sh = [sh for sh in secs if sname(sh[0]) == ".text"][0]
for i in range(0, text_sh[5], 4):
    w = struct.unpack_from("<I", d, text_sh[4]+i)[0]
    regs = ((w>>21)&31, (w>>16)&31, (w>>11)&31)
    if 28 in regs or 26 in regs or 27 in regs:
        sys.exit(f"FATAL: kernel reserved reg ($gp/$k0/$k1) touched at .text+0x{i:x}: 0x{w:08x}")
sym_sh = [sh for sh in secs if sh[1] == 2][0]
strtab = d[secs[sym_sh[6]][4]:secs[sym_sh[6]][4]+secs[sym_sh[6]][5]]
syms = [(strtab[struct.unpack_from("<I", d, sym_sh[4]+o)[0]:strtab.index(b'\x00', struct.unpack_from("<I", d, sym_sh[4]+o)[0])].decode(),
         struct.unpack_from("<IIIBBH", d, sym_sh[4]+o)[5]) for o in range(0, sym_sh[5], sym_sh[9])]
for sh in secs:
    if sh[1] == 9:
        for o in range(0, sh[5], 8):
            r_off, r_info = struct.unpack_from("<II", d, sh[4]+o)
            if (r_info & 0xff) == 4 and syms[r_info >> 8][1] == 0:
                sys.exit(f"FATAL: external R_MIPS_26 on {syms[r_info >> 8][0]}")
undef = [nm for nm, shndx in syms if shndx == 0 and nm]
print(f"curator_mac_usb.ko ABI GATE PASS: .text={text_sh[5]}B, $gp/$k0/$k1=0, ext_R_MIPS_26=0, syms={undef}")
PYEOF
  ls -lh "$OUT/curator_mac_usb.ko"

  if [ -d "$ROOT/third_party/rcheevos/src" ]; then
    echo "==> Building Curator RA Proxy Core for R36HD MIPS32r2 ($OUT/curator_ra_proxy_libretro.so)..."
    zig cc -target mipsel-linux-gnueabihf.2.17 -mcpu=mips32r2 -mnan=legacy -mfp32 \
      -O2 -shared -fPIC -ffunction-sections -fdata-sections -Wl,--gc-sections -Wl,-s \
      -I"$ROOT/third_party/rcheevos/include" -I"$ROOT/third_party/rcheevos/src/libretro" \
      -I"$ROOT/third_party/esp32-ai/runtime" -I"$ROOT/tools" -I"$FSRC" \
      -DRC_CLIENT_SUPPORTS_HASH -Wno-unused-function \
      "$ROOT/tools/curator_ra_proxy.c" \
      "$ROOT"/third_party/rcheevos/src/api/*.c \
      "$ROOT"/third_party/rcheevos/src/client/*.c \
      "$ROOT"/third_party/rcheevos/src/hash/*.c \
      "$ROOT"/third_party/rcheevos/src/libretro/rc_libretro.c \
      "$ROOT"/third_party/rcheevos/src/runtime/*.c \
      "$ROOT"/third_party/rcheevos/src/util/*.c \
      -lm -lpthread -ldl \
      -o "$OUT/curator_ra_proxy_libretro.so"
    ls -lh "$OUT/curator_ra_proxy_libretro.so"
  fi
}

if [ "$TARGET" = "mac" ] || [ "$TARGET" = "both" ]; then build_mac; fi
if [ "$TARGET" = "mips" ] || [ "$TARGET" = "both" ]; then build_mips; fi
