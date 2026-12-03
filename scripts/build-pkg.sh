#!/bin/sh
# Builds the installer, build/macos/T-Time-<version>.pkg, from build/macos/T-Time.app
# (run scripts/build-macos.sh first; for a release, sign and notarize the app
# before packaging so the stapled copy is what ships).
#
# It installs the input method into /Library/Input Methods and T-Time Tools into
# /Applications (all users, needs an administrator password), shows the licence,
# and tells the user the two steps macOS leaves to them: log out and in, then
# add the input source.
#
# Environment:
#   PKG_SIGN_IDENTITY  a "Developer ID Installer: ..." identity; without it the
#                      package is unsigned and macOS warns on other Macs.
set -eu
cd "$(dirname "$0")/.."

APP=build/macos/T-Time.app
TOOLS="build/macos/T-Time Tools.app"
[ -d "$APP" ] || { echo "$APP not found: run scripts/build-macos.sh first" >&2; exit 1; }
[ -d "$TOOLS" ] || { echo "$TOOLS not found: run scripts/build-macos.sh first" >&2; exit 1; }
VERSION=$(plutil -extract CFBundleShortVersionString raw "$APP/Contents/Info.plist")
W=build/macos/pkg
FINAL="build/macos/T-Time-$VERSION.pkg"
rm -rf "$W" "$FINAL"
mkdir -p "$W/root/Library/Input Methods" "$W/tools-root/Applications" "$W/res" "$W/scripts" "$W/tools-scripts"

# What gets installed. ditto keeps the code signature and extended attributes.
ditto "$APP" "$W/root/Library/Input Methods/T-Time.app"
ditto "$TOOLS" "$W/tools-root/Applications/T-Time Tools.app"
cp macos/installer/postinstall "$W/scripts/postinstall"

# Never let the installer "relocate" to another copy of an app it finds (such
# as one in build/): bundles must land in /Library/Input Methods and /Applications.
reloc() {
  pkgbuild --analyze --root "$1" "$2" >/dev/null
  /usr/libexec/PlistBuddy -c "Set :0:BundleIsRelocatable false" "$2" 2>/dev/null \
    || /usr/libexec/PlistBuddy -c "Add :0:BundleIsRelocatable bool false" "$2"
}
reloc "$W/root" "$W/components.plist"
reloc "$W/tools-root" "$W/tools-components.plist"
pkgbuild --root "$W/root" --component-plist "$W/components.plist" --scripts "$W/scripts" \
  --identifier io.github.ttime-ime.inputmethod.TTime.pkg --version "$VERSION" \
  --install-location / "$W/component.pkg" >/dev/null

# T-Time Tools is its own, optional choice in the installer.
cp macos/installer/tools-postinstall "$W/tools-scripts/postinstall"
pkgbuild --root "$W/tools-root" --component-plist "$W/tools-components.plist" --scripts "$W/tools-scripts" \
  --identifier io.github.ttime-ime.inputmethod.TTime.tools --version "$VERSION" \
  --install-location / "$W/tools.pkg" >/dev/null

# One tiny package per look; the installer lets the user pick one. Each leaves its
# name where the app finds it, as the default until the user changes it in Settings.
# Only killme is plugged in for now; add the others back here, and to distribution.xml.
STYLES="killme"
for style in $STYLES; do
  mkdir -p "$W/style-$style/Library/Application Support/T-Time"
  printf '%s\n' "$style" > "$W/style-$style/Library/Application Support/T-Time/default-style"
  pkgbuild --root "$W/style-$style" --identifier "io.github.ttime-ime.inputmethod.TTime.style-$style" \
    --version "$VERSION" --install-location / "$W/style-$style.pkg" >/dev/null
done

# The licence screen: the project's licence, then third-party notices.
{
  echo "T-Time is licensed under either of the Apache License 2.0 or the MIT license,"
  echo "at your option."
  echo
  echo "=============================== MIT ==============================="
  cat LICENSE-MIT
  echo
  echo "=========================== Apache-2.0 ============================"
  cat LICENSE-APACHE
  echo
  echo "====================== Bundled font: Noto Serif Tibetan ======================"
  echo "Used in T-Time's own windows. Copyright the Noto Project Authors."
  echo "Licensed under the SIL Open Font License 1.1:"
  echo
  cat macos/Resources/OFL-NotoSerifTibetan.txt
  echo
  echo "====================== Bundled font: Nunito ======================"
  echo "Used for Bubblegum interface typography. Copyright The Nunito Project Authors."
  echo "Licensed under the SIL Open Font License 1.1:"
  echo
  cat macos/Resources/Fonts/OFL-Nunito.txt
  echo
  echo "=============================== Artwork ==============================="
  echo "The illustrations and logos, by Daniel Morgan, are licensed under Creative"
  echo "Commons Attribution 4.0 International (CC BY 4.0):"
  echo "https://creativecommons.org/licenses/by/4.0/"
} > "$W/res/license.txt"
# The installer's web view shows no images in its pages (a linked or embedded one
# is a "?" placeholder), so the logo is only the background picture, bottom left.
cp macos/installer/background.png "$W/res/"
cp macos/installer/welcome.html macos/installer/conclusion.html "$W/res/"
sed "s/@VERSION@/$VERSION/g" macos/installer/distribution.xml > "$W/distribution.xml"
productbuild --distribution "$W/distribution.xml" --resources "$W/res" --package-path "$W" "$W/unsigned.pkg" >/dev/null
rm -rf "$W/expanded"
pkgutil --expand "$W/unsigned.pkg" "$W/expanded"
if [ -n "${PKG_SIGN_IDENTITY:-}" ]; then
  pkgutil --flatten "$W/expanded" "$W/flat.pkg"
  productsign --sign "$PKG_SIGN_IDENTITY" --timestamp "$W/flat.pkg" "$FINAL" >/dev/null
  pkgutil --check-signature "$FINAL"
else
  pkgutil --flatten "$W/expanded" "$FINAL"
  echo "note: $FINAL is UNSIGNED (set PKG_SIGN_IDENTITY to sign it)"
fi
echo "built $FINAL"
