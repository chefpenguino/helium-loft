#!/usr/bin/env bash
# Installs helium-loft in the place of Helium, on Arch Linux and its relatives:
#
#   curl -fsSL https://raw.githubusercontent.com/chefpenguino/helium-loft/main/install.sh | bash
#
# It adds a signed package repository, so updates come along with all others.
set -euo pipefail

repo=https://github.com/chefpenguino/helium-loft
key=14BDAF2D0E7468E5B4A36C940BF07D7F4E96E99D
cfg=
trap 'rm -f "$cfg"' EXIT

stop() {
    printf '%s\n' "$@" >&2
    exit 1
}

# The second number of Helium's version goes up with each new one of Chromium.
get_major() {
    cut -d. -f1,2 <<<"$1"
}

main() {
    local ours theirs
    [ "$(uname -m)" = x86_64 ] || stop 'There are only builds for x86_64.'
    command -v pacman >/dev/null ||
        stop 'This is for Arch Linux and its relatives. The AppImage is for all others:' "$repo/releases/latest"

    # A profile can be damaged by a Chromium that's older than the one before.
    ours="$(curl -fsSL "$repo/releases/download/pacman/helium-loft.db" |
        bsdtar -tf - | sed -n 's|^helium-loft-\([^/]*\)/$|\1|p')" ||
        stop "The packages at $repo can't be reached."
    theirs="$(pacman -Q helium-browser-bin 2>/dev/null | cut -d' ' -f2)" || true
    if [ -n "$theirs" ] && [ "$(vercmp "$(get_major "$theirs")" "$(get_major "$ours")")" -gt 0 ]; then
        stop "Your Helium ($theirs) is newer than helium-loft ($ours), which follows within a day or two." \
            'Please try again then. Nothing was changed.'
    fi

    curl -fsSL "$repo/raw/main/package/helium-loft.asc" | sudo pacman-key --add -
    sudo pacman-key --lsign-key "$key"
    pacman-conf --repo-list | grep -qx helium-loft ||
        printf '\n[helium-loft]\nServer = %s/releases/download/pacman\n' "$repo" |
        sudo tee -a /etc/pacman.conf >/dev/null

    # Sync only [helium-loft] so we neither force a full system upgrade (-Syu)
    # nor leave other repos' sync databases out of date (-Sy), and avoid an
    # unresolvable conflict if another repo (e.g. CachyOS) has a pending
    # upgrade for helium-browser-bin.
    cfg="$(mktemp)"
    awk '/^[[:space:]]*\[/{s=$0; gsub(/^[[:space:]]+|[[:space:]]+$/,"",s); keep=(s=="[options]" || s=="[helium-loft]")} keep' \
        /etc/pacman.conf >"$cfg"
    chmod 644 "$cfg"
    sudo pacman --config "$cfg" -Sy
    rm -f "$cfg"

    # Asks before it removes Helium. The keyboard isn't connected to this script
    # when it comes from curl.
    sudo pacman -S helium-loft </dev/tty
}

main
