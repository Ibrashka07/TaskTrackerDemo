#!/usr/bin/env bash
# Build the Release AppDir natively on a Linux host supported by linuxdeployqt.
set -euo pipefail

usage() {
    printf 'Usage: %s QMAKE6 LINUXDEPLOYQT [BUILD_DIR] [OUTPUT_DIR]\n' "$0" >&2
    exit 2
}

[[ $# -ge 2 && $# -le 4 ]] || usage
[[ $(uname -s) == Linux ]] || { echo 'Run this deployment script on Linux.' >&2; exit 1; }
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
qmake=$(command -v -- "$1") || { echo "Qt qmake not found: $1" >&2; exit 1; }
tool=$(command -v -- "$2") || { echo "linuxdeployqt not found: $2" >&2; exit 1; }
# Normalize directory paths, but preserve launcher names (e.g. qmake symlinks).
qmake=$(cd -- "$(dirname -- "$qmake")" && pwd)/$(basename -- "$qmake")
tool=$(cd -- "$(dirname -- "$tool")" && pwd)/$(basename -- "$tool")
build_dir=$(realpath -e -- "${3:-$root/build/cmake-release}")
output_dir=$(realpath -m -- "${4:-$root/dist/linux}")
[[ ! -e $output_dir && ! -L $output_dir ]] || { echo "Output already exists: $output_dir" >&2; exit 1; }

qt_version=$("$qmake" -query QT_VERSION)
[[ $qt_version == 6.* ]] || { echo "Expected qmake from the Qt 6 build kit; found $qt_version." >&2; exit 1; }
qt_libdir=$("$qmake" -query QT_INSTALL_LIBS)
[[ -d $qt_libdir ]] || { echo "Qt library directory not found: $qt_libdir" >&2; exit 1; }

cmake --build "$build_dir" --config Release
parent=$(dirname -- "$output_dir")
mkdir -p -- "$parent"
staging=$(mktemp -d -- "$parent/.linux-staging.XXXXXX")
trap 'rm -rf -- "$staging"' EXIT
appdir="$staging/TaskTrackerDemo.AppDir"
cmake --install "$build_dir" --config Release --strip --prefix "$appdir/usr"

desktop="$appdir/usr/share/applications/TaskTrackerDemo.desktop"
install -Dm644 -- "$root/packaging/linux/TaskTrackerDemo.desktop" "$desktop"
install -Dm644 -- "$root/packaging/linux/TaskTrackerDemo.png" \
    "$appdir/usr/share/icons/hicolor/256x256/apps/TaskTrackerDemo.png"
[[ -x $appdir/usr/bin/TaskTrackerDemo ]]

# The install step removes build RPATH. Give dependency discovery the build
# kit's Qt libraries for this command only, not at clean-machine runtime.
LD_LIBRARY_PATH="$qt_libdir${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
    "$tool" "$desktop" "-qmake=$qmake" -bundle-non-qt-libs \
    -extra-plugins=sqldrivers/libqsqlite.so,tls

[[ -x $appdir/AppRun ]] || { echo 'Deployment is incomplete: no executable AppRun.' >&2; exit 1; }
for pattern in 'libQt6Core.so*' 'libqxcb.so' 'libqsqlite.so'; do
    if [[ -z $(find "$appdir" -name "$pattern" -print -quit) ]]; then
        echo "Deployment is incomplete: missing $pattern." >&2
        exit 1
    fi
done

# -T treats a destination created concurrently as a collision, not a parent.
mv -T -- "$appdir" "$output_dir"
printf 'Linux AppDir: %s\nLaunch with: %s/AppRun\n' "$output_dir" "$output_dir"
