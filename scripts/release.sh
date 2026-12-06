#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds the release images into dist/ and, with --release, publishes them.
# A slim port of monster-cyberspace's scripts/release.sh.
#
#   scripts/release.sh --dist-only                 build dist/ from this tree
#   scripts/release.sh --release --version 0.2.0   build, sign, commit VERSION,
#                                                  tag v0.2.0 and publish
#
# --release normally runs only in .github/workflows/release.yml (Actions ->
# Release -> Run workflow), which holds the signing key. It needs:
#   OTA_SIGNING_KEY_FILE  the ECDSA P-256 private key (ota_signing_key.pem)
#   gh                    signed in, with push rights
#
# dist/ gets, for tag vX.Y.Z:
#   philo-dashboard-tab5-vX.Y.Z.bin           whole flash image, at 0x0 (USB)
#   philo-dashboard-tab5-vX.Y.Z-ota.bin       the app alone (OTA, web flasher)
#   philo-dashboard-tab5-vX.Y.Z-ota.bin.sig   its signature (src/ota.cpp)
#   SHA256SUMS
set -euo pipefail

cd "$(dirname "$0")/.."
PIO=${PIO:-pio}
ENV=tab5
NAME=philo-dashboard

mode="" version="" yes=0
usage() { sed -n '4,22p' "$0" | sed 's/^# \{0,1\}//'; exit "${1:-0}"; }
while [ $# -gt 0 ]; do
  case "$1" in
    --dist-only) mode=dist ;;
    --release) mode=release ;;
    --version) version=${2:-}; shift ;;
    -y) yes=1 ;;
    -h|--help) usage 0 ;;
    *) echo "unknown option: $1" >&2; usage 1 ;;
  esac
  shift
done
[ -n "$mode" ] || usage 1

if [ "$mode" = release ]; then
  version=${version#v}
  if ! [[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    echo "--release needs --version X.Y.Z" >&2; exit 1
  fi
  tag="v$version"
  [ -n "${OTA_SIGNING_KEY_FILE:-}" ] && [ -r "$OTA_SIGNING_KEY_FILE" ] || {
    echo "OTA_SIGNING_KEY_FILE must name the signing key" >&2; exit 1; }
  [ "$(git rev-parse --abbrev-ref HEAD)" = main ] || { echo "releases are cut from main" >&2; exit 1; }
  [ -z "$(git status --porcelain)" ] || { echo "the tree has uncommitted changes" >&2; exit 1; }
  git fetch --tags --quiet
  if git rev-parse -q --verify "refs/tags/$tag" >/dev/null; then
    echo "$tag already exists" >&2; exit 1
  fi
  if [ "$yes" != 1 ]; then
    read -r -p "Release $tag? [y/N] " a
    [ "$a" = y ] || exit 1
  fi
  echo "$tag" > VERSION
else
  tag=$(tr -d '[:space:]' < VERSION)
fi

rm -rf dist .pio/build/$ENV
mkdir -p dist
"$PIO" run -e "$ENV"

out=.pio/build/$ENV
base=$NAME-$ENV-$tag
cp "$out/firmware.factory.bin" "dist/$base.bin"
cp "$out/firmware.bin" "dist/$base-ota.bin"
cp "$out/firmware.elf" "dist/$base.elf"   # debug symbols, never published

if [ -n "${OTA_SIGNING_KEY_FILE:-}" ]; then
  openssl dgst -sha256 -sign "$OTA_SIGNING_KEY_FILE" -out "dist/$base-ota.bin.sig" "dist/$base-ota.bin"
  openssl ec -in "$OTA_SIGNING_KEY_FILE" -pubout 2>/dev/null > dist/.pub.pem
  openssl dgst -sha256 -verify dist/.pub.pem -signature "dist/$base-ota.bin.sig" "dist/$base-ota.bin" >/dev/null
  rm -f dist/.pub.pem
fi
sum() { if command -v sha256sum >/dev/null; then sha256sum -- "$@"; else shasum -a 256 -- "$@"; fi; }
(cd dist && shopt -s nullglob && files=(*.bin *.sig) && sum "${files[@]}" > SHA256SUMS)
ls -l dist

[ "$mode" = release ] || exit 0

git add VERSION
if ! git diff --cached --quiet; then  # VERSION may already name this release
  git commit -m "Release $tag [skip ci]" -m "Signed-off-by: $(git config user.name) <$(git config user.email)>"
fi
git tag -a "$tag" -m "$tag"
git push origin main "$tag"
assets=(dist/*.bin dist/*.sig dist/SHA256SUMS)
gh release create "$tag" "${assets[@]}" --title "$tag" --generate-notes --verify-tag
echo "Published $tag"
