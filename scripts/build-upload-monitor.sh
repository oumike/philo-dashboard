#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Build, flash and open the serial monitor (as monster-cyberspace's script).
# Run with --help for the options.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR/.."

ENV_NAME=tab5
EXPECTED_CHIP="ESP32-P4"
PORT=""
ERASE_FIRST=false
FULLCLEAN=false
JUST_BUILD=false
RUN_TESTS=false
MONITOR=true

show_usage() {
	cat <<USAGE
Usage: $0 [--port|-p PORT] [--erase|-E] [--fullclean|-F] [--just-build|-B] [--test|-T] [--no-monitor|-N]
  With no options: build the Tab5 firmware, flash it and open the monitor.
  --port, -p PORT   Serial port (default: the only USB serial port found)
  --erase, -E       Erase the whole flash while uploading (wipes saved settings)
  --fullclean, -F   Run PlatformIO fullclean before building
  --just-build, -B  Compile only: no upload, no monitor, no device needed
  --test, -T        Run the native lib/core tests first (stops if they fail)
  --no-monitor, -N  Don't open the serial monitor after flashing
  Set PIO=/path/to/pio to use a particular PlatformIO.
USAGE
}

format_duration() {
	local total="$1"
	printf "%dm %02ds" "$((total / 60))" "$((total % 60))"
}

# The pioarduino platform refuses post-releases such as 6.2.0.post1, so the
# PlatformIO copy that lands in .pio-core/penv can't build this project.
find_pio() {
	local c
	for c in "${PIO:-}" "$(command -v pio 2>/dev/null || true)" "$HOME/.platformio/penv/bin/pio"; do
		[ -n "$c" ] && [ -x "$c" ] || continue
		case "$c" in */.pio-core/*) continue ;; esac
		if "$c" --version 2>/dev/null | grep -q 'post'; then
			echo "[PIO] Skipping $c ($("$c" --version)): the platform rejects post-releases." >&2
			continue
		fi
		echo "$c"
		return
	done
	echo "PlatformIO CLI not found: install it, or set PIO=/path/to/pio." >&2
	exit 1
}

find_port() {
	local ports=()
	for p in /dev/cu.usbmodem* /dev/ttyACM*; do
		[ -e "$p" ] && ports+=("$p")
	done
	if [ "${#ports[@]}" -eq 1 ]; then
		echo "${ports[0]}"
		return
	fi
	if [ "${#ports[@]}" -eq 0 ]; then
		echo "[PIO] No USB serial port found. Plug in the Tab5 (data cable, USB-C)," >&2
		echo "      or hold BOOT and tap RESET for download mode." >&2
	else
		echo "[PIO] Several USB serial ports: ${ports[*]}. Pick one with --port." >&2
	fi
	exit 1
}

# Boards get swapped on the same port: never write to anything but a Tab5.
check_chip() {
	local out chip
	out="$("$PIO_BIN" pkg exec -p tool-esptoolpy -- esptool.py --port "$PORT" chip_id 2>&1)" || true
	chip="$(printf '%s\n' "$out" | sed -n 's/^Chip type: *\([^ ]*\).*/\1/p' | head -1)"
	[ -n "$chip" ] || chip="$(printf '%s\n' "$out" | sed -n 's/.*Detecting chip type\.\.\. *\([^ ]*\).*/\1/p' | head -1)"
	if [ "$chip" != "$EXPECTED_CHIP" ]; then
		echo "[PIO] $PORT is '${chip:-unknown}', not an $EXPECTED_CHIP (Tab5). Not flashing." >&2
		printf '%s\n' "$out" | tail -5 >&2
		exit 1
	fi
	echo "[PIO] $PORT is an $chip."
}

while [ "$#" -gt 0 ]; do
	case "$1" in
		--port|-p)
			[ "$#" -ge 2 ] || { echo "--port needs a value"; exit 1; }
			PORT="$2"
			shift
			;;
		--erase|-E)      ERASE_FIRST=true ;;
		--fullclean|-F)  FULLCLEAN=true ;;
		--just-build|-B) JUST_BUILD=true ;;
		--test|-T)       RUN_TESTS=true ;;
		--no-monitor|-N) MONITOR=false ;;
		--help|-h)       show_usage; exit 0 ;;
		*)
			echo "Unknown argument: $1"
			show_usage
			exit 1
			;;
	esac
	shift
done

if [ "$JUST_BUILD" = true ] && [ "$ERASE_FIRST" = true ]; then
	echo "--erase needs a connected device; it cannot be combined with --just-build."
	exit 1
fi

PIO_BIN="$(find_pio)"
START_TS="$(date +%s)"

# The native tests and the firmware share .pio/build, so they run one after
# the other, never together.
if [ "$RUN_TESTS" = true ]; then
	echo "[PIO] Native tests..."
	"$PIO_BIN" test -e native
fi

if [ "$FULLCLEAN" = true ]; then
	echo "[PIO] Full clean ($ENV_NAME)..."
	"$PIO_BIN" run -e "$ENV_NAME" -t fullclean
fi

if [ "$JUST_BUILD" = true ]; then
	echo "[PIO] Build ($ENV_NAME)..."
	"$PIO_BIN" run -e "$ENV_NAME"
	BIN_PATH=".pio/build/${ENV_NAME}/firmware.bin"
	[ -f "$BIN_PATH" ] && echo "[PIO] $BIN_PATH: $(( $(wc -c <"$BIN_PATH") / 1024 )) KB"
	echo "[PIO] Done in $(format_duration $(( $(date +%s) - START_TS )))."
	exit 0
fi

[ -n "$PORT" ] || PORT="$(find_port)"
check_chip

UPLOAD_TARGET="upload"
UPLOAD_LABEL="Upload"
if [ "$ERASE_FIRST" = true ]; then
	UPLOAD_TARGET="erase_upload"
	UPLOAD_LABEL="Erase flash and upload"
fi

echo "[PIO] $UPLOAD_LABEL ($ENV_NAME) on $PORT..."
"$PIO_BIN" run -e "$ENV_NAME" -t "$UPLOAD_TARGET" --upload-port "$PORT"
echo "[PIO] Build and upload took $(format_duration $(( $(date +%s) - START_TS )))."

ELF_PATH=".pio/build/${ENV_NAME}/firmware.elf"
BIN_PATH=".pio/build/${ENV_NAME}/firmware.bin"
if [ -f "$ELF_PATH" ]; then
	ELF_SHA="$(shasum -a 256 "$ELF_PATH" | awk '{print $1}')"
	echo "[PIO] ELF SHA256: $ELF_SHA"
	echo "[PIO] Runtime monitor should show: ELF file SHA256: ${ELF_SHA:0:16}"
fi
if [ -f "$BIN_PATH" ]; then
	echo "[PIO] BIN SHA256: $(shasum -a 256 "$BIN_PATH" | awk '{print $1}')"
fi

if [ "$MONITOR" = true ]; then
	echo "[PIO] Monitor ($ENV_NAME)..."
	"$PIO_BIN" device monitor -e "$ENV_NAME" --port "$PORT"
fi
