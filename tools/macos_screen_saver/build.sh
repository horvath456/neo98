#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Makes build/<Name> (Neo98).saver from the game machine of a Windows screen
# saver (Machine > Game machines, with the argument /s). It installs nothing.
#   tools/macos_screen_saver/build.sh "$HOME/Neo98/Spielmaschinen/3D Pipes" [picture]
# The picture, 3:2 or so, is the thumbnail in System Settings.
set -eu
machine=${1:?the folder of a game machine}
root=$(cd "$(dirname "$0")/../.." && pwd)
[ -f "$machine/settings.ini" ] || { echo "no game machine: $machine" >&2; exit 1; }
machine=$(cd "$machine" && pwd) # the saver runs in another folder
[ -d "$root/build/Neo98.app" ] || { echo "build Neo98 first: python3 neo98.py app" >&2; exit 1; }
name="$(basename "$machine") (Neo98)"
out="$root/build/$name.saver"
rm -rf "$out"
mkdir -p "$out/Contents/MacOS" "$out/Contents/Helpers" "$out/Contents/Resources"
/usr/bin/clang++ -std=c++20 -fobjc-arc -O2 -Wall -arch arm64 -arch arm64e -mmacosx-version-min=14.0 -bundle \
    -framework Cocoa -framework ScreenSaver -framework QuartzCore \
    "$root/tools/macos_screen_saver/Neo98SaverView.mm" -o "$out/Contents/MacOS/Neo98Saver"
/bin/cp -c -R "$root/build/Neo98.app" "$out/Contents/Helpers/Neo98.app"
if [ -n "${2:-}" ]; then
    /usr/bin/sips -s format png -z 142 216 "$2" --out "$out/Contents/Resources/thumbnail.png" >/dev/null
    /usr/bin/sips -s format png -z 284 432 "$2" --out "$out/Contents/Resources/thumbnail@2x.png" >/dev/null
fi
plist="$out/Contents/Info.plist"
/usr/bin/plutil -create xml1 "$plist"
set_text() { /usr/bin/plutil -insert "$1" -string "$2" "$plist"; }
set_text CFBundleIdentifier "local.neo98.saver.$(basename "$machine" | tr -cd 'A-Za-z0-9')"
set_text CFBundleName "$name"
set_text CFBundleExecutable Neo98Saver
set_text CFBundlePackageType BNDL
set_text CFBundleInfoDictionaryVersion 6.0
set_text CFBundleShortVersionString 1.0
set_text CFBundleVersion 1
set_text NSPrincipalClass Neo98SaverView
set_text Neo98GameMachine "$machine"
/usr/bin/codesign --force --sign - "$out"
/usr/bin/codesign --verify --deep "$out"
echo "$out"
