#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-KTune-Proprietary
# Regenerates docs/screenshots/*.png from the sample data (--mock), in Breeze
# Light and Breeze Dark, without touching the user's own settings.
# Usage: tools/screenshots.sh [path/to/ktune]
set -euo pipefail

repo="$(cd "$(dirname "$0")/.." && pwd)"
bin="${1:-$repo/build/bin/ktune}"
out="$repo/docs/screenshots"
mkdir -p "$out"

pages=(
  "overview:overview/main"
  "cleanup:storage/cleanup"
  "disk-usage:storage/usage"
  "processes:performance/processes"
  "tuning:performance/tuning"
  "startup:startup/main"
  "diagnostics:diagnostics/health"
)

for scheme in BreezeLight BreezeDark; do
  suffix=$([ "$scheme" = BreezeDark ] && echo "-dark" || echo "")
  tmp="$(mktemp -d)"
  trap 'rm -rf "$tmp"' EXIT
  mkdir -p "$tmp/config" "$tmp/data" "$tmp/cache" "$tmp/runtime"
  chmod 700 "$tmp/runtime"
  {
    cat "/usr/share/color-schemes/$scheme.colors"
    printf '\n[Icons]\nTheme=%s\n' "$([ "$scheme" = BreezeDark ] && echo breeze-dark || echo breeze)"
    printf '\n[General]\nfont=Noto Sans,10,-1,5,400,0,0,0,0,0,0,0,0,0,0,1\nsmallestReadableFont=Noto Sans,8,-1,5,400,0,0,0,0,0,0,0,0,0,0,1\n'
    printf '\n[KDE]\nwidgetStyle=Breeze\n'
  } > "$tmp/config/kdeglobals"

  for entry in "${pages[@]}"; do
    name="${entry%%:*}"
    section="${entry#*:}"
    env -i HOME="$tmp" PATH="$PATH" \
      XDG_CONFIG_HOME="$tmp/config" XDG_DATA_HOME="$tmp/data" XDG_CACHE_HOME="$tmp/cache" XDG_RUNTIME_DIR="$tmp/runtime" \
      XDG_DATA_DIRS="${XDG_DATA_DIRS:-/usr/local/share:/usr/share}" \
      LANG=en_US.UTF-8 LANGUAGE=en LC_ALL=en_US.UTF-8 \
      QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME=kde \
      KTUNE_SCREENSHOT="$out/$name$suffix.png" KTUNE_SCREENSHOT_SECTION="$section" \
      dbus-run-session -- "$bin" --mock >/dev/null 2>&1 || true
    echo "$out/$name$suffix.png"
  done
  rm -rf "$tmp"
  trap - EXIT
done
