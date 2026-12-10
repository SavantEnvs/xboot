#!/usr/bin/env bash
#
# mayhem/build.sh — build xboot's fuzz harnesses and the functional self-test.
#
# xboot is a bare-metal bootloader/OS whose own build links a freestanding image (and its x64
# "sandbox" machine needs SDL2/libdrm/alsa). The harnesses don't need any of that: they compile
# the first-party parsers (JSON, URI, UTF-8, base64, ...) together with xboot's OWN libc/libm
# as host objects, against xboot's own headers (-nostdinc), the same way upstream's sandbox
# machine does it: xboot's libc symbols are renamed to xboot_* (the -D list from
# src/arch/x64/mach-sandbox/xboot.mk) so they coexist with the host libc. The allocator renames
# are left out, so allocations go to the host (ASan) malloc.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC/src"
OUT="$SRC/mayhem/out"
mkdir -p "$OUT"

# xboot's libc renames, minus the allocator ones (host malloc/free instead of lib/libc/malloc).
NS=$(grep -o -- '-D[A-Za-z0-9_]*=xboot_[A-Za-z0-9_]*' arch/x64/mach-sandbox/xboot.mk \
	| grep -v -E '=xboot_(malloc|memalign|realloc|calloc|free)$' | tr '\n' ' ')
INC="-Iinclude -Iarch/x64/include -Iarch/x64/mach-sandbox/include -Ilib/libc/include -Ilib/libm/include"
BASEFLAGS="-std=gnu99 -ffreestanding -fno-builtin -nostdinc -isystem $($CC -print-resource-dir)/include $INC $NS -D__SANDBOX__ -D__ALLOCA_H__ -Dalloca=__builtin_alloca -w"

# The library sources every target links: xboot's own libc/libm plus the parsers under test.
SOURCES=(
	lib/libc/string/*.c
	lib/libc/ctype/*.c
	lib/libc/stdlib/*.c
	lib/libc/stdio/sprintf.c lib/libc/stdio/snprintf.c lib/libc/stdio/vsnprintf.c
	lib/libc/charset/charset.c
	lib/libc/crypto/base64.c
	lib/libm/*.c
	lib/libx/json.c
	lib/libx/uri.c
	"$SRC/mayhem/harnesses/stubs.c"
)
# The VFS stack for the filesystem targets: xboot's device/kobj registry, the block layer, the VFS
# and the filesystem drivers, plus host stand-ins for the scheduler/RTC (harnesses/stubs_kernel.c).
# Linked whole-archive: the drivers register themselves through initcalls nothing else references.
FS_SOURCES=(
	kernel/core/device.c kernel/core/kobj.c kernel/core/notifier.c
	lib/libx/div.c lib/libx/ssize.c
	$(ls lib/libc/time/*.c | grep -v -E '/(gettimeofday|settimeofday)\.c$')
	driver/block/block.c driver/block/partition/*.c
	kernel/vfs/vfs.c
	kernel/vfs/fat/*.c kernel/vfs/tar/tar.c kernel/vfs/cpio/cpio.c kernel/vfs/ext4/*.c kernel/vfs/ram/ram.c
	kernel/xfs/xfs.c kernel/xfs/archiver.c kernel/xfs/archiver-tar.c
	lib/libc/path/*.c lib/libc/crypto/sha1.c
	driver/gnss/gnss.c
	"$SRC/mayhem/harnesses/stubs_kernel.c"
)
# The shell target: the command registry, the shell interpreter and ONE real command (echo),
# plus the environment (read by $VAR expansion) and output stubs (harnesses/stubs_shell.c).
# Linked whole-archive into fuzz_shell only (the commands register through initcalls).
SH_SOURCES=(
	kernel/command/command.c kernel/shell/shell.c kernel/command/cmd-echo.c
	lib/libc/environ/*.c
	"$SRC/mayhem/harnesses/stubs_shell.c"
)
# The sound target: the sound loader and the xfs directory archiver it reads the asset through.
# sound.c #includes the vendored stb_vorbis decoder, but the harness only feeds the first-party WAV path.
# Linked whole-archive into fuzz_sound only.
SND_SOURCES=(kernel/sound/sound.c kernel/xfs/archiver-dir.c)
HARNESSES=(fuzz_json fuzz_uri fuzz_charset fuzz_base64)
FS_TARGETS=(fat tar cpio ext4)

# Per-file UBSan relaxations (docs: record why). json.c's first pass deliberately uses
# u.object.values (initially NULL) as a byte counter (`values + string_length + 1`), which UBSan's
# pointer-overflow check reports as "applying non-zero offset to null pointer" on EVERY object with a
# key; only that one check is relaxed, only on json.c. ASan and the rest of UBSan stay halting.
extra_flags() {
	case "$1" in
	lib/libx/json.c) echo "-fno-sanitize=pointer-overflow" ;;
	esac
}

# build_lib <dir> <lib name> <array name> <flags...>: compile the array's sources into
# <dir>/<lib name>.a (in parallel).
build_lib() {
	local dir="$1" lib="$2"; local -n srcs="$3"; shift 3
	rm -rf "$dir"; mkdir -p "$dir"
	local i=0 s pids=() p
	for s in "${srcs[@]}"; do
		i=$((i + 1))
		$CC $BASEFLAGS "$@" $(extra_flags "$s") -c "$s" -o "$dir/$i-$(basename "$s" .c).o" &
		pids+=($!)
		if [ ${#pids[@]} -ge "$MAYHEM_JOBS" ]; then
			for p in "${pids[@]}"; do wait "$p"; done; pids=()
		fi
	done
	for p in "${pids[@]}"; do wait "$p"; done
	ar rcs "$dir/$lib.a" "$dir"/*.o
}

# 1) Sanitized, instrumented library for the fuzzers (-fsanitize=fuzzer-no-link puts SanCov on
#    the project code, not just the harness).
FUZZ_CFLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -O1 -fsanitize=fuzzer-no-link"
build_lib "$OUT/fuzz" libxboot SOURCES $FUZZ_CFLAGS
build_lib "$OUT/fuzz-fs" libxbootfs FS_SOURCES $FUZZ_CFLAGS
build_lib "$OUT/fuzz-sh" libxbootsh SH_SOURCES $FUZZ_CFLAGS
build_lib "$OUT/fuzz-snd" libxbootsnd SND_SOURCES $FUZZ_CFLAGS -Iexternal/stb_vorbis-1.21
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.c" -o "$OUT/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"

# 2) Each harness twice: libFuzzer binary and run-once standalone reproducer.
for h in "${HARNESSES[@]}"; do
	$CC $BASEFLAGS $FUZZ_CFLAGS -c "$SRC/mayhem/harnesses/$h.c" -o "$OUT/$h.o"
	$CC $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OUT/$h.o" "$OUT/lsan_off.o" \
		"$OUT/fuzz/libxboot.a" -o "$OUT/$h"
	$CC $SANITIZER_FLAGS $DEBUG_FLAGS "$OUT/standalone_main.o" "$OUT/$h.o" "$OUT/lsan_off.o" \
		"$OUT/fuzz/libxboot.a" -o "$OUT/$h-standalone"
done

# Filesystem targets: one harness source, built per filesystem name.
FSLIBS="-Wl,--whole-archive $OUT/fuzz-fs/libxbootfs.a -Wl,--no-whole-archive $OUT/fuzz/libxboot.a"
FSLD="-Wl,-T,$SRC/mayhem/harnesses/initcalls.ld"
for fs in "${FS_TARGETS[@]}"; do
	h=fuzz_fs_$fs
	$CC $BASEFLAGS $FUZZ_CFLAGS -DFSNAME="\"$fs\"" -c "$SRC/mayhem/harnesses/fuzz_fs.c" -o "$OUT/$h.o"
	$CC $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE $FSLD "$OUT/$h.o" "$OUT/lsan_off.o" \
		$FSLIBS -o "$OUT/$h"
	$CC $SANITIZER_FLAGS $DEBUG_FLAGS $FSLD "$OUT/standalone_main.o" "$OUT/$h.o" "$OUT/lsan_off.o" \
		$FSLIBS -o "$OUT/$h-standalone"
done
SHLIBS="-Wl,--whole-archive $OUT/fuzz-sh/libxbootsh.a -Wl,--no-whole-archive"
SNDLIBS="-Wl,--whole-archive $OUT/fuzz-snd/libxbootsnd.a -Wl,--no-whole-archive"
for h in fuzz_xfs fuzz_partition fuzz_gnss fuzz_shell fuzz_sound; do
libs="$FSLIBS"
[ "$h" = fuzz_shell ] && libs="$SHLIBS $FSLIBS"
[ "$h" = fuzz_sound ] && libs="$SNDLIBS $FSLIBS"
$CC $BASEFLAGS $FUZZ_CFLAGS -c "$SRC/mayhem/harnesses/$h.c" -o "$OUT/$h.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE $FSLD "$OUT/$h.o" "$OUT/lsan_off.o" $libs -o "$OUT/$h"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS $FSLD "$OUT/standalone_main.o" "$OUT/$h.o" "$OUT/lsan_off.o" $libs \
	-o "$OUT/$h-standalone"
done

# 3) Functional self-test (known-answer checks of the same public APIs), NORMAL flags.
build_lib "$OUT/test" libxboot SOURCES -O2 $COVERAGE_FLAGS
build_lib "$OUT/test-fs" libxbootfs FS_SOURCES -O2 $COVERAGE_FLAGS
$CC $BASEFLAGS -O2 $COVERAGE_FLAGS -c "$SRC/mayhem/harnesses/selftest.c" -o "$OUT/selftest.o"
$CC $COVERAGE_FLAGS $FSLD "$OUT/selftest.o" -Wl,--whole-archive "$OUT/test-fs/libxbootfs.a" \
	-Wl,--no-whole-archive "$OUT/test/libxboot.a" -o "$OUT/xboot_selftest"

# 4) Upstream's own whitebox suite (src/wboxtest), NORMAL flags. Only the groups that run on a host:
#    crypto/* (aes128/256, base64, crc8/16/32, ecdsa256, rc4, sha1, sha256), path/{basename,dirname},
#    stdio/sprintf and block/ramdisk (through the real driver registry, probe_device() and the
#    blk-ramdisk driver). Left out: stdio/printf (no assert, it only prints), benchmark-* (timing,
#    no asserts), camera/dma/g2d (need those devices), graphic (needs the libcg render stack) and
#    task (needs the scheduler).
WBT_SOURCES=(
	wboxtest/wboxtest.c wboxtest/crypto/*.c wboxtest/path/*.c wboxtest/stdio/sprintf.c
	wboxtest/block/ramdisk.c
	$(ls lib/libc/crypto/*.c | grep -v -E "/(base64|sha1)\.c$") lib/libx/slist.c lib/libx/lsort.c lib/libc/stdio/vasprintf.c
	kernel/core/driver.c kernel/core/dtree.c driver/block/blk-ramdisk.c
)
build_lib "$OUT/test-wbt" libxbootwbt WBT_SOURCES -O2 $COVERAGE_FLAGS -Iwboxtest
$CC $BASEFLAGS -Iwboxtest -O2 $COVERAGE_FLAGS -c "$SRC/mayhem/harnesses/wboxtest_main.c" -o "$OUT/wboxtest_main.o"
$CC $COVERAGE_FLAGS $FSLD "$OUT/wboxtest_main.o" -Wl,--whole-archive "$OUT/test-wbt/libxbootwbt.a" \
	"$OUT/test-fs/libxbootfs.a" -Wl,--no-whole-archive "$OUT/test/libxboot.a" -o "$OUT/xboot_wboxtest"
echo "built: ${HARNESSES[*]} ${FS_TARGETS[*]/#/fuzz_fs_} fuzz_xfs fuzz_partition fuzz_gnss fuzz_shell fuzz_sound xboot_selftest xboot_wboxtest"
