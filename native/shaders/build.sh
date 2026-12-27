#!/bin/sh
# Regenerates the embedded SPIR-V. Only needed after editing a shader; requires glslc (shaderc).
set -eu
cd "$(dirname "$0")"
for stage in vert frag; do glslc -O -mfmt=num "model.$stage" -o "model.$stage.inc"; done
