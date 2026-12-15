#!/bin/bash
# state-sync.sh save|restore  - copy the durable orchestration state between the state directory and the repository.
#   save     $DCC_ORCH_HOME (default ~/dcc-plan) -> scripts/orchestration/state/ (or $DCC_STATE_DIR); commit the result.
#   restore  scripts/orchestration/state/ -> $DCC_ORCH_HOME, for a new machine. Refuses a non-empty state directory
#            unless --force. Edit hosts.conf afterwards (the ssh targets are placeholders).
# Kept: progress log, briefs/, reports/, gaps/ (without compiled host binaries), scratch/ analysis scripts, top-level
# logs and tables, calibration json, hosts.conf, and the small hand-written probe sources found at most two levels
# under probe/. Not kept: generated probe trees, builds, anything over 64 KB under probe/, and the prompt/plan copies
# at the top level (docs/ holds the maintained versions).
# The snapshot is committed to the repository, which is also checked out on Windows: a file or directory whose name
# (before the first dot) is a Windows device name (con, prn, aux, nul, com0-9, lpt0-9) cannot be checked out there, so
# `save` stores it with a trailing underscore on that name (com1.sh -> com1_.sh) and `restore` removes the underscore.
# `save` fails when a path still has a character or ending Windows rejects.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
HOME_DIR=${DCC_ORCH_HOME:-$HOME/dcc-plan}
STATE=${DCC_STATE_DIR:-$HERE/state}
RESERVED='.*/(con|prn|aux|nul|com[0-9]|lpt[0-9])(\..*)?$'
MANGLED='.*/(con|prn|aux|nul|com[0-9]|lpt[0-9])_(\..*)?$'

# rename_entries <dir> <find-regex> <sed-expression>: rename the entries under <dir> (deepest first) matching the
# regex; the sed expression turns the name's stem (the part before the first dot) into the new stem.
rename_entries() {
    find "$1" -depth -mindepth 1 -regextype posix-extended -iregex "$2" | while IFS= read -r path; do
        name=${path##*/}
        stem=${name%%.*}
        target=${path%/*}/$(printf '%s' "$stem" | sed -E "$3")${name#"$stem"}
        if [ -d "$path" ] && [ -d "$target" ]; then
            cp -a "$path/." "$target/" && rm -rf "$path"
        else
            mv -f "$path" "$target"
        fi
    done
}

case "${1:-}" in
save)
    [ -d "$HOME_DIR" ] || { echo "no state directory $HOME_DIR" >&2; exit 1; }
    mkdir -p "$STATE"
    cd "$HOME_DIR"
    {
        find . -maxdepth 1 -type f ! -name hosts.conf ! -name ast-binding-plan.md ! -name 'execute-*.md' \
            ! -name worker-template.md ! -name reviewer-template.md | sed 's|^\./||'
        find briefs reports scratch gaps -type f ! -name host ! -name '*.pyc' ! -path '*/__pycache__/*' 2>/dev/null
        find probe -maxdepth 2 -type f -size -64k \( -name '*.c' -o -name '*.h' -o -name '*.md' -o -name '*.txt' \
            -o -name '*.py' -o -name '*.sh' -o -name '*.patch' -o -name '*.csv' -o -name '*.json' \) 2>/dev/null
    } | rsync -a --files-from=- . "$STATE/"
    if [ -f hosts.conf ]; then
        sed -E 's/[A-Za-z0-9_.-]+@[0-9]+(\.[0-9]+){3}/<user>@<address>/g' hosts.conf > "$STATE/hosts.conf"
    fi
    sed -E 's/[A-Za-z0-9_.-]+@[0-9]+(\.[0-9]+){3}/<user>@<address>/g' progress.md > "$STATE/progress.md"
    rename_entries "$STATE" "$RESERVED" 's/$/_/'
    bad=$(cd "$STATE" && find . -mindepth 1 \( -name '*[<>:"|?*\\]*' -o -name '* ' -o -name '*.' \) | head -5)
    if [ -n "$bad" ]; then
        echo "saved paths Windows cannot check out (rename or delete them in $HOME_DIR):" >&2
        echo "$bad" >&2
        exit 1
    fi
    echo "saved $HOME_DIR -> $STATE"
    ;;
restore)
    [ -d "$STATE" ] || { echo "no saved state $STATE" >&2; exit 1; }
    if [ -n "$(ls -A "$HOME_DIR" 2>/dev/null)" ] && [ "${2:-}" != "--force" ]; then
        echo "$HOME_DIR already has state; it is newer than the snapshot unless the machine is new. Use 'restore --force' to overwrite." >&2
        exit 1
    fi
    mkdir -p "$HOME_DIR"
    rsync -a "$STATE/" "$HOME_DIR/"
    rename_entries "$HOME_DIR" "$MANGLED" 's/_$//'
    echo "restored $STATE -> $HOME_DIR"
    ;;
*)
    echo "usage: $0 save|restore [--force]" >&2
    exit 2
    ;;
esac
