#!/bin/sh
# SpaceJamRecomp on Linux and Mac, and AppRun of the AppImage: setup.py with the Python beside it.
here=$(cd "$(dirname "$(readlink -f "$0" 2>/dev/null || echo "$0")")" && pwd)
exec "$here/toolchain/python/bin/python3" -X utf8 -B "$here/setup.py" "$@"
