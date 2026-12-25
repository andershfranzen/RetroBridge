set -eu
result() { echo "$1"; exit 0; }
lib="$HOME/.local/lib/retrobridge-community"
for tool in ip ss timeout zenity; do command -v "$tool" >/dev/null || result tools; done
command -v xfreerdp3 >/dev/null || command -v xfreerdp >/dev/null || result tools
/usr/bin/python3 "$lib/pairing.py" check || result route
host=$(/usr/bin/python3 "$lib/pairing.py" fields | sed -n 1p)
[[ -d "$HOME/RetroBridge Files" && ! -L "$HOME/RetroBridge Files" ]] || result folder
if systemctl --user is-active --quiet retrobridge-community-display.service; then
  [[ -f "$XDG_RUNTIME_DIR/retrobridge-community/display" ]] && result private
  result starting
fi
if ss -Htnp state established dst "$host:3389" | grep -q xfreerdp; then result active; fi
/usr/bin/python3 "$lib/agent.py" verify || result offline
result ready
