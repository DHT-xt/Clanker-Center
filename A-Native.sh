#!/bin/sh
set -eu
cd "$(dirname "$0")"
exec "./build/native_ui" "$@"
