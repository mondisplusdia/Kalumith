#!/usr/bin/env bash
# Run from the project root after make. Never elevate the agent.
set -eu
cd -- "$(dirname -- "$0")"
[[ -x ./build/main ]] || { echo 'Run make first.' >&2; exit 1; }

if [[ $(tty) =~ ^/dev/tty[0-9]+$ ]]; then
    # Console fonts may affect other VTs. Require an explicit font choice.
    : "${ZONCISE_TTY_FONT:?Choose an installed large console font, e.g. ter-132n}"
    command -v setfont >/dev/null || { echo 'Install kbd for setfont.' >&2; exit 1; }
    dir=$(mktemp -d)
    backup=$dir/original.psf
    restore() {
        if [[ -s $backup ]] && ! setfont "$backup"; then
            echo "Restore manually with setfont $backup" >&2
            exit 1
        fi
        rm -f -- "$backup"
        rmdir -- "$dir"
    }
    trap restore EXIT
    trap 'exit 130' INT
    trap 'exit 143' TERM
    trap 'exit 129' HUP
    setfont -O "$backup"
    [[ -s $backup ]] || exit 1
    [[ $ZONCISE_TTY_FONT != -* ]] || exit 1
    setfont "$ZONCISE_TTY_FONT"
    ./build/main
else
    exec gnome-terminal --wait --working-directory="$PWD" --zoom="${ZONCISE_ZOOM:-1.5}" -- "$PWD/build/main"
fi
