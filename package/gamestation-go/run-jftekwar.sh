#!/bin/sh
set -eu

package_dir=$(CDPATH= cd "$(dirname "$0")" && pwd) || exit 70
executable=$package_dir/tekwar
lib_dir=$package_dir/lib
controller_db=$package_dir/gamecontrollerdb.txt
data_dir=${TEKWAR_DATA_DIR:-/sdcard/Games/Build Engine/gamedata/tekwar}
profile_home=${TEKWAR_HOME:-/sdcard/bin/jftekwar}
render_size=${TEKWAR_AGSG_RENDER_SIZE:-640x480}

usage() {
    printf 'Usage: %s [--data-dir DIRECTORY] [JfTekWar arguments...]\n' "$0" >&2
}

if [ "${1:-}" = "--data-dir" ]; then
    [ "$#" -ge 2 ] && [ -n "$2" ] || { usage; exit 64; }
    data_dir=$2
    shift 2
fi

[ -x "$executable" ] || { printf 'JfTekWar executable is unavailable: %s\n' "$executable" >&2; exit 70; }
[ -d "$lib_dir" ] || { printf 'JfTekWar library directory is unavailable: %s\n' "$lib_dir" >&2; exit 70; }
[ -r "$controller_db" ] || { printf 'controller database is unavailable: %s\n' "$controller_db" >&2; exit 70; }
[ -d "$data_dir" ] || {
    printf 'TekWar data directory is unavailable: %s (or use --data-dir).\n' "$data_dir" >&2
    exit 66
}
[ -d "$profile_home" ] || {
    printf 'TekWar profile parent directory is unavailable: %s (set TEKWAR_HOME to override).\n' "$profile_home" >&2
    exit 73
}

LD_LIBRARY_PATH=$lib_dir${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
export HOME=$profile_home LD_LIBRARY_PATH TEKWAR_DATA_DIR=$data_dir TEKWAR_AGSG_RENDER_SIZE=$render_size
if [ -z "${SDL_GAMECONTROLLERCONFIG:-}" ]; then
    SDL_GAMECONTROLLERCONFIG=$(sed -e 's/\r$//' -e '/^[[:space:]]*#/d' -e '/^[[:space:]]*$/d' "$controller_db" | paste -sd ';' -)
    [ -n "$SDL_GAMECONTROLLERCONFIG" ] || { printf 'controller database is empty.\n' >&2; exit 70; }
    export SDL_GAMECONTROLLERCONFIG
fi

cd "$package_dir" || exit 70
exec "$executable" "$@"
