#!/bin/sh
# tests/anki_ui.sh "profile folder" [picture folder] : runs build/check-anki on a throwaway copy of a collection.
set -eu
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
mkdir "$work/prefs" "$work/Usuário 1"
cp "$1/collection.anki2" "$work/Usuário 1/collection.anki2"
ln -s "$1/collection.media" "$work/Usuário 1/collection.media"
CLANKER_ANKI="$work/Usuário 1/collection.anki2" XDG_DATA_HOME="$work/data" build/check-anki "$work/prefs/" ${2:+"$2"}
