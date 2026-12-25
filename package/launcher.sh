#!/usr/bin/env bash
# Starts helium-loft with the profile of Helium. Takes the place of Helium's own
# helium-wrapper. The build fills in the version, see .github/workflows/build.yml.

chromium=@CHROMIUM@
released=@RELEASED@

here="$(dirname "$(readlink -f "$0")")"
config="${XDG_CONFIG_HOME:-$HOME/.config}"
cache="${XDG_CACHE_HOME:-$HOME/.cache}/helium-loft"

notify() {
    echo "$1. $2" >&2
    notify-send --app-name='Helium Loft' --icon="$here/product_logo_256.png" "$@" 2>/dev/null
}

# helium-loft follows Helium's releases with a delay. An older Chromium can
# damage a profile that a newer one has used.
if [[ "$(cat "$config/net.imput.helium/Last Version" 2>/dev/null)" =~ ^[0-9]+ ]] &&
    ((BASH_REMATCH[0] > chromium)); then
    notify 'Helium Loft is not up to date yet' \
        "Helium has used your profile with Chromium ${BASH_REMATCH[0]}, and this is still $chromium. The update should be out within a day or two. Please use Helium until then."
    exit 1
fi

# Helium has a new version at least every two weeks. This speaks up once a day
# if there wasn't any.
days=$((($(date +%s) - released) / 86400))
if ((days > 16)) && [ -z "$(find "$cache/warned" -mtime -1 2>/dev/null)" ]; then
    mkdir -p "$cache"
    touch "$cache/warned"
    notify "Helium Loft is $days days old" \
        "It's probably missing security fixes. If there's no update, please use Helium until there is." &
fi

# The same places for flags as in Helium's package for Arch Linux.
mapfile -t flags < <(cat /etc/helium-browser-flags.conf "$config/helium-browser-flags.conf" 2>/dev/null |
    grep -v '^[[:space:]]*#' | xargs -r printf '%s\n')
read -ra more_flags <<<"${HELIUM_USER_FLAGS:-}"

# The AppImage has already set this to its own file.
export CHROME_WRAPPER="${LOFT_WRAPPER:-$here/helium-wrapper}"
unset LOFT_WRAPPER
export CHROME_VERSION_EXTRA='Helium Loft'
export LD_LIBRARY_PATH="$here:$here/lib:$here/lib.target${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
# Helium would offer to send these to its makers.
export BREAKPAD_DUMP_LOCATION="$cache/crashes"

exec "$here/helium" "${flags[@]}" "${more_flags[@]}" "$@"
