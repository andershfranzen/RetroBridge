#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
[[ $(id -u) != 0 ]] || { echo "Run this as your desktop user, without sudo."; exit 1; }
/usr/bin/python3 -c 'import ssl; assert getattr(ssl,"HAS_PSK",False)' 2>/dev/null || {
  echo "Install a system Python 3.13+ build with TLS PSK support."; exit 1; }
for tool in ip timeout; do command -v "$tool" >/dev/null || { echo "Missing $tool. Install iproute2 and coreutils."; exit 1; }; done
if [[ -f SHA256SUMS ]]; then sha256sum --quiet -c SHA256SUMS; fi
sdk="$HOME/.local/lib/retrobridge-community/sdk"
mkdir -p "$(dirname "$sdk")"
tmp=$(mktemp -d "$HOME/.local/lib/retrobridge-community/.dependencies-XXXXXX")
trap 'rm -rf -- "$tmp"' EXIT
if command -v uv >/dev/null; then
  uv pip install --python /usr/bin/python3 --target "$tmp" --only-binary=:all: --require-hashes -r requirements.txt
else
  /usr/bin/python3 -m pip install --target "$tmp" --only-binary=:all: --require-hashes -r requirements.txt || {
    echo 'Install uv or python3-pip and retry.'; exit 1; }
fi
/usr/bin/python3 -I -c 'import sys;sys.path.insert(0,sys.argv[1]);from mcp import ClientSession;from mcp.server.fastmcp import FastMCP' "$tmp"
save_previous() {
  [[ -x $HOME/.local/bin/retrobridge-community && -d $HOME/.local/lib/retrobridge-community ]] || return 0
  local base="$HOME/.local/share/retrobridge-rollback"
  mkdir -p "$base"
  local stage
  stage=$(mktemp -d "$base/.save-XXXXXX")
  (
    cd "$HOME/.local"
    for target in bin/retrobridge-{community,mcp,update,rollback} lib/retrobridge-community share/applications/retrobridge-community.desktop share/icons/hicolor/scalable/apps/retrobridge-community.svg share/licenses/retrobridge-community share/systemd/user/retrobridge-community{,-display}.service; do
      if [[ -e $target ]]; then cp -a --parents "$target" "$stage"; fi
    done
  )
  if [[ -d $base/previous ]]; then mv "$base/previous" "$stage.old"; fi
  mv "$stage" "$base/previous"
  rm -rf -- "$stage.old"
}
if [[ -f SHA256SUMS ]]; then
  if ! ldd app/bin/retrobridge-community > /dev/null 2>&1 || ldd app/bin/retrobridge-community 2>&1 | grep 'not found'; then
    echo "Install Qt 6 Quick and Controls, or build from source for your distribution."
    exit 1
  fi
  mkdir -p "$HOME/.local"
  save_previous
  cp -R app/. "$HOME/.local/"
else
  [[ -f build/RetroBridge.exe && -f build/SystemTools.exe ]] || { bin/bootstrap-xp; bin/xp; }
  bin/build
  ctest --test-dir build --output-on-failure
  save_previous
  cmake --install build --prefix "$HOME/.local"
fi
if [[ -d "$sdk" ]]; then mv "$sdk" "$tmp.previous"; fi
mv "$tmp" "$sdk" || { if [[ -d "$tmp.previous" ]]; then mv "$tmp.previous" "$sdk"; fi; exit 1; }
if [[ -d "$tmp.previous" ]]; then rm -rf -- "$tmp.previous"; fi
app="$HOME/.local/bin/retrobridge-community"
/usr/bin/python3 - "$app" <<'PY'
from pathlib import Path
import sys
entry=Path.home()/".local/share/applications/retrobridge-community.desktop"
path=sys.argv[1].replace('%','%%').replace('"','\\"')
entry.write_text(entry.read_text().replace("Exec=retrobridge-community",f'Exec="{path}"'))
PY
if [[ -z ${RB_TEST_INSTALL:-} ]]; then
  systemctl --user daemon-reload 2>/dev/null || true
fi
echo "Installed RetroBridge Community. Start it from Applications or run $app"
