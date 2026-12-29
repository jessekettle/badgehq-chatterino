#!/usr/bin/env bash
# Builds BadgeHQ Chatterino for the Mac it runs on, into build-mac/.
#   scripts/build-mac.sh            build
#   scripts/build-mac.sh --install  build and put it in Applications
# Needs Homebrew and Xcode 26 or its command line tools.
set -euo pipefail

QT_VERSION=6.9.3
APP=BadgeHQChatterino.app

[ "$(uname -s)" = Darwin ] || { echo "This only runs on a Mac."; exit 1; }
command -v brew > /dev/null || { echo "Install Homebrew first: https://brew.sh"; exit 1; }
xcode-select -p > /dev/null 2>&1 || { echo "Run this first: xcode-select --install"; exit 1; }

printf '#include <stop_token>\nstd::stop_token t;\n' |
    c++ -std=c++20 -fsyntax-only -x c++ - 2> /dev/null ||
    { echo "Update Xcode (or its command line tools) to version 26 first."; exit 1; }

cd "$(dirname "$0")/.."
root="$PWD"
build="$root/build-mac"
tools="$build/tools"
mkdir -p "$tools"
export MACOSX_DEPLOYMENT_TARGET="${MACOSX_DEPLOYMENT_TARGET:-13.0}"
export HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_NO_INSTALL_CLEANUP=1

echo "== Libraries"
for package in boost openssl@3 webp rapidjson cmake ninja meson nasm pkgconf p7zip; do
    brew list "$package" > /dev/null 2>&1 || brew install "$package"
done
git submodule update --init --recursive

echo "== Qt $QT_VERSION"
qt="$tools/qt/$QT_VERSION/macos"
if [ ! -x "$qt/bin/macdeployqt" ]; then
    python3 -m venv "$tools/venv"
    "$tools/venv/bin/pip" install --quiet aqtinstall
    "$tools/venv/bin/aqt" install-qt mac desktop "$QT_VERSION" clang_64 \
        -m qtimageformats -O "$tools/qt"
fi

echo "== Video tools"
video="$tools/video/install"
if [ ! -f "$tools/video/done" ]; then
    MOLTORINO_VIDEO_WORKSPACE="$tools/video" MOLTORINO_VIDEO_PREFIX="$video" \
        MOLTORINO_VIDEO_ARCHS="$(uname -m)" bash .CI/build-video-dependencies.sh
    touch "$tools/video/done"
fi

echo "== App"
cd "$build"
rm -rf "$APP" "bin/$APP"
cmake -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_DEPLOYMENT_TARGET="$MACOSX_DEPLOYMENT_TARGET" \
    -DCMAKE_PREFIX_PATH="$qt;$video;$(brew --prefix)" \
    -DOPENSSL_ROOT_DIR="$(brew --prefix openssl@3)" \
    -DMOLTORINO_MEDIA_TOOLS_DIR="$video/support/media" \
    -DUSE_PRECOMPILED_HEADERS=OFF \
    -DCHATTERINO_NO_AVIF_PLUGIN=ON \
    -DFORCE_JSON_GENERATION=OFF \
    -DMOLTORINO_VELOPACK=OFF \
    -DBUILD_TESTS="${BUILD_TESTS:-OFF}" \
    "$root"
cmake --build . --target chatterino -- -k 0
if [ "${BUILD_TESTS:-OFF}" = ON ]; then
    cmake --build . --target badgehq-test
    ./bin/badgehq-test
fi

echo "== Bundle"
# reads the AVIF pictures 7TV uses
[ -f kimg.zip ] || curl -fsSL -o kimg.zip \
    "https://github.com/nerixyz/kimageformats-binaries/releases/download/cont/kimageformats-macos-14-$QT_VERSION.zip"
# only programs can be next to the program, or it can't be signed
contents="bin/$APP/Contents"
mkdir -p "$contents/Resources/licenses"
mv "$contents/MacOS/support/media/licenses" "$contents/Resources/licenses/media"
unset Qt5_DIR
Qt6_DIR="$qt" MACOS_CODESIGN_CERTIFICATE=- bash "$root/.CI/MacDeploy.sh"
# for databases the app doesn't use
rm -f "$APP"/Contents/PlugIns/sqldrivers/libqsql{odbc,psql,mimer}.dylib
if find "$APP" -type f -perm -u+x -exec otool -L {} + 2> /dev/null |
    grep -E "^[[:space:]]+(/opt/homebrew|/usr/local|$build)"; then
    echo "Works on this Mac only: the app uses the files above from outside itself."
fi
codesign --force --deep -s - "$APP"
codesign --verify --deep "$APP"
"$APP/Contents/MacOS/BadgeHQChatterino" --version

if [ "${1:-}" = --install ]; then
    rm -rf "/Applications/$APP"
    ditto "$APP" "/Applications/$APP"
    echo "Installed in Applications."
else
    echo "Done: $build/$APP"
fi
