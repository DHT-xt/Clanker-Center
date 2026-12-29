#!/bin/sh
# Writes A-Native.desktop and B-RmlUi.desktop for the place where this copy of the project is. A desktop entry needs
# full paths, so the files belong to one computer and Git ignores them. Run it again after moving the folder.
set -eu
cd "$(dirname "$0")/.."
here=$(pwd)
# Inside the quotes of Exec these characters are escaped, and the backslash once more as in any value.
command=$(printf '%s' "$here" | sed -e 's/[\\"`$]/\\&/g' -e 's/\\/\\\\/g' -e 's/%/%%/g')
picture=$(printf '%s' "$here" | sed 's/\\/\\\\/g')
entry() { # file, title, program, picture
  cat > "$1" <<E
[Desktop Entry]
Type=Application
Name=Clanker Center — $2
Terminal=false
Exec="$command/$3"
Icon=$picture/$4
Categories=Development;
E
  chmod +x "$1"
  echo "Ready: $1"
}
entry A-Native.desktop "A — Native UI" A-Native.sh assets/ascii/clanker-256.png
entry B-RmlUi.desktop "B — RmlUi" B-RmlUi.sh assets/logo.png
