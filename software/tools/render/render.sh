#!/bin/sh
# Builds the render tool for a chain (if needed) and runs it.
#   software/tools/render/render.sh <chain> [options] <in.wav|mp3|flac | gen:...> <out.wav>
# See render.cpp for the options. Example:
#   software/tools/render/render.sh flinch --bpm 120 --at 1 "set flinch.hold 1" --at 3 "set flinch.hold 0" gen:pluck out.wav
set -e
dir=$(cd "$(dirname "$0")" && pwd)
if [ $# -lt 1 ]; then
    echo "usage: $0 <chain> [options] <in.wav|mp3|flac | gen:...> <out.wav>" >&2
    echo "chains: $(cd "$dir/../../pedal/app/chains" && ls *.cpp | sed 's/\.cpp$//' | tr '\n' ' ')" >&2
    exit 2
fi
chain=$1
shift
make -s -C "$dir" CHAIN="$chain" >&2
exec "$dir/build/render-$chain" "$@"
