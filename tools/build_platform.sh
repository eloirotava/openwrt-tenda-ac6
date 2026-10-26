#!/bin/sh
# Private build only. Does not publish, connect to the router or flash it.
set -eu
[ "${GITHUB_ACTIONS:-}" = true ] || { echo "Build permitido apenas no GitHub Actions" >&2; exit 2; }
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
tree="$root/upstream"
report="$root/reports/platform-build"
mkdir -p "$report"
# Protect against launching two builds of this tree.
exec 9>"$report/build.lock"
flock -n 9 || { echo "A build already owns this tree" >&2; exit 1; }
printf '%s\n' "$$" > "$report/pid"
finish() {
	rc=$?
	printf '%s\n' "$rc" > "$report/exit-code"
	date -u +%FT%TZ > "$report/finished-at"
}
trap finish EXIT
rm -f "$report/exit-code" "$report/finished-at"
date -u +%FT%TZ > "$report/started-at"
grep -qx 'CONFIG_TARGET_bcm53xx_generic_DEVICE_tenda_ac6-v1=y' "$tree/.config"
test "$(git -C "$tree" rev-parse HEAD)" = d266501ad6188cce279a487b1ce61f4f327cd496
cp "$tree/.config" "$report/config"
export FORCE_UNSAFE_CONFIGURE=1
printf '%s\n' download > "$report/stage"
make -C "$tree" -j2 download
printf '%s\n' compile > "$report/stage"
make -C "$tree" -j2 V=s
printf '%s\n' complete > "$report/stage"
find "$tree/bin/targets/bcm53xx/generic" -maxdepth 1 -type f -name '*tenda_ac6-v1*' -exec sha256sum {} + > "$report/image-sha256"
