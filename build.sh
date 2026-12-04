#!/bin/sh
# Rebuilds Pocket Card Club without the Android SDK.
# Needs: clang + lld (with aarch64/x86_64 targets), python3 with Pillow + numpy, and a JDK (jarsigner) to sign.
set -e
ROOT=$(cd "$(dirname "$0")" && pwd)
OUT="$ROOT/out-$(date +%Y%m%d-%H%M%S)"; mkdir -p "$OUT"
[ -f "$ROOT/data/fontdata.h" ] || python3 "$ROOT/tools/mkfont.py" "$ROOT/data/fontdata.h"
[ -f "$ROOT/data/venues_img.h" ] || python3 "$ROOT/tools/render_venues.py" "$ROOT/data/venues_img.h" "$OUT"
mkdir -p "$ROOT/build"
python3 "$ROOT/tools/mkdata.py" "$ROOT/data/fontdata.h" "$ROOT/data/venues_img.h" "$ROOT/build/gamedata.bin" "$ROOT/src/gamedata_meta.h"
for A in aarch64:arm64-v8a x86_64:x86_64; do
  T=${A%%:*}; ABI=${A##*:}; B="$ROOT/build/$ABI"; mkdir -p "$B/stub"
  for L in c:stub_libc android:stub_android aaudio:stub_aaudio; do
    clang --target=$T-linux-android26 -w -shared -nostdlib -fuse-ld=lld -Wl,-soname,lib${L%%:*}.so -o "$B/stub/lib${L%%:*}.so" "$ROOT/tools/${L##*:}.c"
  done
  clang --target=$T-linux-android26 -O2 -fPIC -shared -nostdlib -ffreestanding -fno-builtin-malloc -fno-stack-protector -fno-math-errno -fvisibility=hidden -w \
    -fuse-ld=lld -Wl,-soname,libholdem.so -Wl,-z,max-page-size=16384 -Wl,--hash-style=both -Wl,-z,noexecstack -Wl,--no-undefined \
    -o "$B/libholdem.so" "$ROOT/src/main.c" "$B/stub/libc.so" "$B/stub/libandroid.so" "$B/stub/libaaudio.so"
  llvm-strip --strip-unneeded "$B/libholdem.so"
done
python3 "$ROOT/tools/mkapk.py" "$OUT/unsigned.apk"
KS=${KEYSTORE:-$ROOT/release.jks}
if [ -f "$KS" ] && [ -n "$KEYSTORE_PASS" ]; then
  jarsigner -keystore "$KS" -storepass "$KEYSTORE_PASS" -sigalg SHA256withRSA -digestalg SHA-256 -signedjar "$OUT/PocketCardClub.apk" "$OUT/unsigned.apk" "${KEY_ALIAS:-holdem}"
  echo "Built $OUT/PocketCardClub.apk"
else
  echo "Built $OUT/unsigned.apk (not signed: set KEYSTORE and KEYSTORE_PASS to sign it)"
fi
