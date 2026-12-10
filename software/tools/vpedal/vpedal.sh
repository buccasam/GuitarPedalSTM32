#!/bin/sh
# Builds the virtual pedal for a chain (if needed) and runs it.
#   software/tools/vpedal/vpedal.sh <chain> [options]
# See vpedal.cpp for the options. Example:
#   software/tools/vpedal/vpedal.sh flinch --list-devices; software/tools/vpedal/vpedal.sh flinch --in 1 --out 2 --channel 1
set -e
dir=$(cd "$(dirname "$0")" && pwd)
if [ $# -lt 1 ]; then
    echo "usage: $0 <chain> [options]" >&2
    echo "chains: $(cd "$dir/../../pedal/app/chains" && ls *.cpp | sed 's/\.cpp$//' | tr '\n' ' ')" >&2
    exit 2
fi
chain=$1
shift
make -s -C "$dir" CHAIN="$chain" >&2
exec "$dir/build/vpedal-$chain" "$@"
