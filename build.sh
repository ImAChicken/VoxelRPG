#!/usr/bin/env bash
# Builds the game and the server (Release) on Linux. The Linux side of build.bat
# and package.bat; see BUILDING.txt. Works from anywhere (it goes to the repo root).
#   ./build.sh             game + server only (fast)
#   ./build.sh tests       also every headless test program in tests/
#   ./build.sh check       build everything, then run every test (each should end "all passed")
#   ./build.sh package     build, then make dist/VoxelRPG-Client-Linux.zip and dist/VoxelRPG-Server-Linux.zip
#   ./build.sh clean       delete build/ (the next build downloads the libraries again)
# VOXELRPG_BUILD_DIR=<folder> builds somewhere other than build/.
set -euo pipefail
cd "$(dirname "$0")"
B="${VOXELRPG_BUILD_DIR:-build}"
what="${1:-}"

fail() { echo; echo "BUILD FAILED - see the first error above."; exit 1; }

if [ "$what" = "clean" ]; then
    rm -rf "$B"
    echo "Removed $B/"
    exit 0
fi

# GLFW builds for Wayland too when wayland-scanner is there; without it, X11 only
# (the game runs either way: Wayland desktops run X11 programs through XWayland)
extra=()
command -v wayland-scanner >/dev/null 2>&1 || extra+=(-DGLFW_BUILD_WAYLAND=OFF)
jobs="$(nproc 2>/dev/null || echo 4)"

cmake -S . -B "$B" -DCMAKE_BUILD_TYPE=Release -DVOXELRPG_TESTS=ON "${extra[@]}" || fail
if [ "$what" = "tests" ] || [ "$what" = "check" ]; then
    cmake --build "$B" -j"$jobs" || fail
else
    cmake --build "$B" -j"$jobs" --target VoxelRPG VoxelRPG-Server || fail
fi
echo
echo "Built: $B/bin/VoxelRPG and $B/bin/VoxelRPG-Server"

case "$what" in
tests)
    echo "Tests: $B/bin/*_test (run them from the repo root, or: ./build.sh check)"
    ;;
check)
    # every test, from the repo root; the settings and logs they touch put back after
    failed=()
    for t in "$B"/bin/*_test; do
        name="$(basename "$t")"
        if "$t" > "/tmp/voxelrpg_$name.txt" 2>&1; then
            echo "ok    $name"
        else
            echo "FAIL  $name   (its output: /tmp/voxelrpg_$name.txt)"
            failed+=("$name")
        fi
    done
    git checkout -q -- data/settings.toml logs/ 2>/dev/null || true
    echo
    if [ "${#failed[@]}" -eq 0 ]; then echo "All tests passed."; else echo "${#failed[@]} failed: ${failed[*]}"; exit 1; fi
    ;;
package)
    cmake -DBIN="$(cd "$B/bin" && pwd)" -P tools/package.cmake || fail
    echo
    echo "The zips are in the dist folder."
    ;;
esac
