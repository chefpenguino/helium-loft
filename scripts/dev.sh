#!/usr/bin/env bash
# Local development build: Helium's own build steps, tuned for quick rebuilds.
#
#   scripts/dev.sh setup    download, patch and configure the source tree
#   scripts/dev.sh build    compile, only what changed after the first run
#   scripts/dev.sh run      start the result with its own profile
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
. "$root/helium-linux/scripts/shared.sh"
setup_environment

setup() {
    fetch_sources false false
    apply_patches
    if [ ! -f "$_src_dir/.loft.stamp" ]; then
        "$_main_repo/utils/patches.py" apply "$_src_dir" "$root/patches"
        touch "$_src_dir/.loft.stamp"
    fi
    helium_version
    helium_resources

    # Many small libraries instead of one optimized binary, so a small change
    # links in seconds. No debug symbols, they triple the disk use. No ccache,
    # it can't cache C++ modules, which is most of the build.
    write_gn_args >/dev/null
    sed -i -e 's/^is_official_build=true$/is_component_build=true/' \
        -e 's/^symbol_level=1$/symbol_level=0/' -e '/^cc_wrapper/d' "$_out_dir/args.gn"
    gn_gen
}

build() {
    # Chromium's TypeScript step picks up any node_modules above the source tree
    # and fails, so those are hidden from the build.
    local dir="$root" hide=()
    while dir="$(dirname "$dir")" && [ "$dir" != / ]; do
        if [ -d "$dir/node_modules" ]; then hide+=(--tmpfs "$dir/node_modules"); fi
    done

    # The memory limit keeps a heavy build from taking the desktop down with it.
    # Each TypeScript worker would otherwise start one thread per core.
    cd "$_src_dir"
    GOMAXPROCS=2 SISO_PATH="$_src_dir/third_party/siso/cipd/siso" \
        systemd-run --user --scope --quiet --unit=helium-loft-build \
        -p MemoryHigh=22G -p MemoryMax=25G \
        bwrap --dev-bind / / "${hide[@]}" \
        python3 third_party/depot_tools/autoninja.py -C "$_out_dir" "$@" chrome
}

run() {
    "$_out_dir/helium" --user-data-dir="$HOME/.config/helium-loft-dev" "$@"
}

case "${1:-}" in
    setup | build | run) "$@" ;;
    *) sed -n '2,6s/^# \{0,1\}//p' "${BASH_SOURCE[0]}"; exit 1 ;;
esac
