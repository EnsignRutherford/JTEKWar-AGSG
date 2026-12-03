#!/usr/bin/env bash
# Build and stage a native ARMv7 hard-float JfTekWar package for Atari GameStation Go.
set -euo pipefail

die() { printf 'gamestation-go-build: %s\n' "$*" >&2; exit 1; }
: "${SYSROOT:?Set SYSROOT to the GameStation Go Stretch SDK.}"
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cross="${CROSS:-arm-linux-gnueabihf-}"
readelf="${READELF:-${cross}readelf}"
legacy="${LEGACY_SYSROOT:-/home/lebla/armhf-stretch-sysroot}"
gcc6_bin="${GCC6_BIN:-/mnt/d/Development/mame277/.gcc6-toolchain/usr/bin}"
gcc6_root="$(dirname "$(dirname "$gcc6_bin")")"
gcc6_host_lib="${GCC6_HOST_LIB:-$(dirname "$gcc6_bin")/lib/x86_64-linux-gnu}"
gcc6_target_root="${GCC6_TARGET_ROOT:-$(dirname "$gcc6_bin")/arm-linux-gnueabihf}"
gcc6_binutils="${GCC6_BINUTILS:-/usr/bin}"
target_cc="${TARGET_CC:-$gcc6_bin/arm-linux-gnueabihf-gcc-6}"
target_cxx="${TARGET_CXX:-$gcc6_bin/arm-linux-gnueabihf-g++-6}"
output="${OUTPUT_DIR:-$root/package/gamestation-go}"
build="${BUILD_DIR:-$root/obj/gamestation-go}"
runtime="${RUNTIME_LIBDIR:-$SYSROOT/runtime:$SYSROOT/usr/lib/arm-linux-gnueabihf:$SYSROOT/lib/arm-linux-gnueabihf:$gcc6_target_root/lib/arm-linux-gnueabihf}"

for command in "$target_cc" "$target_cxx" "$readelf"; do command -v "$command" >/dev/null || die "missing $command"; done
[[ $("$target_cc" -dumpfullversion -dumpversion) == 6.3.* ]] || die "AGSG GCC 6.3 is required"
[[ -d "$SYSROOT" && -d "$legacy" && -d "$gcc6_host_lib" ]] || die "SDK, compatibility sysroot, or GCC 6 host runtime is unavailable"
[[ -x "$gcc6_root/usr/lib/gcc-cross/arm-linux-gnueabihf/6/cc1" ]] ||
    die "GCC 6 C frontend is unavailable: $gcc6_root/usr/lib/gcc-cross/arm-linux-gnueabihf/6/cc1"

overlay="$build/gamestation-go-linker"
binutils_overlay="$build/gcc6-binutils"
compiler_overlay="$build/gcc6-frontends"
rm -rf "$build"
mkdir -p "$overlay" "$binutils_overlay" "$compiler_overlay"
for lib in libc libdl libm libpthread librt; do
    sed -E -e "s#(^|[[:space:](])/lib/arm-linux-gnueabihf/#\\1$legacy/lib/arm-linux-gnueabihf/#g" \
        -e "s#(^|[[:space:](])/usr/lib/arm-linux-gnueabihf/#\\1$legacy/usr/lib/arm-linux-gnueabihf/#g" \
        "$legacy/usr/lib/arm-linux-gnueabihf/$lib.so" >"$overlay/$lib.so"
done
for tool in as ld ar ranlib nm strip; do
    ln -sf "$gcc6_binutils/arm-linux-gnueabihf-$tool" "$binutils_overlay/$tool"
done
cat >"$build/sdl2-config" <<EOF
#!/bin/sh
case "\${1:-}" in
  --cflags) printf '%s\n' '-I$SYSROOT/usr/include/SDL2' ;;
  --libs) printf '%s\n' '-lSDL2' ;;
  --version) printf '%s\n' '2.0.9' ;;
esac
EOF
chmod 755 "$build/sdl2-config"

common=(--sysroot="$legacy" "-B$compiler_overlay" "-B$binutils_overlay" -march=armv7-a -mfloat-abi=hard -mfpu=neon -fPIE "-isystem$legacy/usr/include" "-isystem$legacy/usr/include/arm-linux-gnueabihf" "-isystem$SYSROOT/usr/include" -DJFTEKWAR_GAMESTATION_GO)
start=(-nostartfiles "$legacy/usr/lib/arm-linux-gnueabihf/Scrt1.o" "$legacy/usr/lib/arm-linux-gnueabihf/crti.o" "$("$target_cc" -print-file-name=crtbeginS.o)")
end=("$legacy/usr/lib/arm-linux-gnueabihf/libc_nonshared.a" "$("$target_cc" -print-file-name=crtendS.o)" "$legacy/usr/lib/arm-linux-gnueabihf/crtn.o")
link=(--sysroot="$legacy" -fno-use-linker-plugin -pie -nodefaultlibs -Wl,--dynamic-linker=/lib/ld-linux-armhf.so.3 '-Wl,-rpath,$ORIGIN/lib' "-L$overlay" "-L$SYSROOT/runtime" "-L$SYSROOT/usr/lib/arm-linux-gnueabihf" "-L$SYSROOT/lib/arm-linux-gnueabihf" "-L$legacy/lib/arm-linux-gnueabihf" -Wl,--no-as-needed -Wl,-l:libgcc_s.so.1 -Wl,-l:libdl.so.2 -Wl,-l:libpthread.so.0 -Wl,-l:librt.so.1 -Wl,-l:libm.so.6 -Wl,-l:libc.so.6 -Wl,-l:ld-linux-armhf.so.3)

g++ -O2 -o "$root/jfbuild/bin2c" "$root/jfbuild/tools/bin2c.cc"
rm -f "$root/jfbuild/libengine.a" "$root/jfbuild/libengineeditor.a" "$root/jfaudiolib/libjfaudiolib.a"

LD_LIBRARY_PATH="$gcc6_host_lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
make -C "$root" tekwar PLATFORM=LINUX CC="$target_cc" CXX="$target_cc" AR="$binutils_overlay/ar" RANLIB="$binutils_overlay/ranlib" HOSTCXX=g++ SDL2CONFIG="$build/sdl2-config" SDLCONFIG_CFLAGS="-I$SYSROOT/usr/include/SDL2" SDLCONFIG_LIBS=-lSDL2 PKGCONFIG=false WITHOUT_GTK=1 USE_POLYMOST=0 USE_OPENGL=0 USE_ASM=0 RELEASE=1 "CFLAGS=${common[*]} -O3 -fomit-frame-pointer -mtune=cortex-a35" "CXXFLAGS=${common[*]} -O3 -fomit-frame-pointer -mtune=cortex-a35" "OURCFLAGS=-W -Wall -fno-strict-aliasing -std=c99 -I$SYSROOT/usr/include/SDL2" "JFAUDIOLIB_CFLAGS=-std=c99" "LDFLAGS=${link[*]} ${start[*]} ${end[*]}"

rm -rf "$output"
mkdir -p "$output/lib" "$output/data"
cp "$root/tekwar" "$output/tekwar"
cp "$root/platform/run-jftekwar.sh" "$output/run-jftekwar.sh"
cp "$root/platform/gamestation-go-gamecontrollerdb.txt" "$output/gamecontrollerdb.txt"
cp "$root/jfbuild/buildlic.txt" "$output/buildlic.txt"
chmod 755 "$output/tekwar" "$output/run-jftekwar.sh"

if [[ -n ${TEKWAR_DATA_DIR:-} ]]; then
    [[ -d "$TEKWAR_DATA_DIR" ]] || die "TEKWAR_DATA_DIR is not a directory"
    cp -a "$TEKWAR_DATA_DIR/." "$output/data/"
else
    cat >"$output/data/README.txt" <<'EOF'
Copy legally owned loose TekWar data here, including tiles000.art, maps, sounds, and SMK files.
Alternatively launch run-jftekwar.sh --data-dir /path/to/owned/TekWar/data.
EOF
fi

needed() { "$readelf" -d "$1" | awk '/\(NEEDED\)/ { gsub(/\[|\]/,"",$NF); print $NF }'; }
baseline() { case $1 in ld-linux-armhf.so.3|libc.so.6|libdl.so.2|libm.so.6|libpthread.so.0|librt.so.1) return 0;; esac; return 1; }
resolve() { local n=$1 d; IFS=:; for d in $runtime; do [[ -e "$d/$n" ]] && { readlink -f "$d/$n"; return; }; done; return 1; }
declare -a queue=("$output/tekwar"); declare -A seen=()
while ((${#queue[@]})); do
    artifact=${queue[0]}; queue=("${queue[@]:1}"); [[ ${seen[$artifact]:-} ]] && continue; seen[$artifact]=1
    while read -r lib; do
        [[ -z $lib ]] && continue
        baseline "$lib" && continue
        dst="$output/lib/$lib"
        [[ -e $dst ]] || cp -L "$(resolve "$lib" || die "missing runtime dependency $lib")" "$dst"
        queue+=("$dst")
    done < <(needed "$artifact")
done

header=$("$readelf" -h "$output/tekwar")
grep -Eq 'Class:[[:space:]]+ELF32' <<<"$header" && grep -Eq 'Machine:[[:space:]]+ARM' <<<"$header" || die "not ARM ELF32"
grep -Eq 'Type:[[:space:]]+DYN' <<<"$header" && grep -Eq 'Flags:.*hard-float ABI' <<<"$header" || die "not hard-float PIE"
"$readelf" -l "$output/tekwar" | grep -Fq 'Requesting program interpreter: /lib/ld-linux-armhf.so.3' || die "incorrect interpreter"
attributes=$("$readelf" -A "$output/tekwar")
grep -Fq 'Tag_CPU_arch: v7' <<<"$attributes" && grep -Fq 'Tag_Advanced_SIMD_arch: NEONv1' <<<"$attributes" && grep -Fq 'Tag_ABI_VFP_args: VFP registers' <<<"$attributes" || die "missing ARMv7/NEON/hard-float attributes"
(cd "$output" && find . -type f -print0 | sort -z | xargs -0 sha256sum > SHA256SUMS)
printf 'Built and validated %s\n' "$output"
