#!/bin/sh
# SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
# SPDX-License-Identifier: MIT
#
# Builds applaunch-fcitx5-<engine>_<version>_all.deb: the shared fcitx5 setup
# of install_fcitx5_ime.sh as a package, one per engine (mozc, anthy, skk).
# apt pulls in fcitx5, the engine and dbus-user-session; postinst configures
# the UID 1000 account.
#
#   sh scripts/ime/build_fcitx5_ime_deb.sh <mozc|anthy|skk> <version> [output-dir]
#
# The three packages ship the same files and run the same service, so only one
# can be installed: each provides, conflicts with and replaces the virtual
# package applaunch-fcitx5-ime, and installing one removes the other.
#
# Install on the device (keeps the GTK/Qt front-ends and config GUI off it):
#   sudo apt install --no-install-recommends ./applaunch-fcitx5-mozc_<version>_all.deb

set -eu
umask 022

usage()
{
    echo "usage: $0 <mozc|anthy|skk> <version> [output-dir]" >&2
    exit 2
}
[ "$#" -ge 2 ] && [ "$#" -le 3 ] || usage
engine=$1
version=$2
out=${3:-.}
case "$engine" in
mozc)
    engine_depends="fcitx5-mozc"
    engine_summary="mozc"
    engine_text=" mozc gives the best conversion; mozc_server stays resident and needs
 the most memory."
    ;;
anthy)
    engine_depends="fcitx5-anthy"
    engine_summary="Anthy"
    engine_text=" Anthy is lighter than mozc and converts phrase by phrase."
    ;;
skk)
    engine_depends="fcitx5-skk, skkdic"
    engine_summary="SKK"
    engine_text=" SKK is the lightest engine; it uses the SKK key operation, which differs
 from mozc and Anthy."
    ;;
*) usage ;;
esac
package=applaunch-fcitx5-$engine
virtual=applaunch-fcitx5-ime
maintainer=${DEB_MAINTAINER:-"CardputerZero launcher (unofficial jpinput build) <noreply@example.invalid>"}

here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root_dir=$(CDPATH= cd -- "$here/../.." && pwd)
epoch=${SOURCE_DATE_EPOCH:-$(git -C "$root_dir" show -s --format=%ct HEAD 2>/dev/null || date +%s)}

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
pkg=$work/$package
lib=$pkg/usr/lib/cardputer-ime

for helper in fcitx5-cardputer-run fcitx5-cardputer-attach fcitx5-cardputer-profile; do
    install -D -m 0755 "$here/$helper" "$lib/$helper"
done

# The unit and the autostart entry point at the copies in the home when
# install_fcitx5_ime.sh installs them; the package installs them system-wide.
install -d "$pkg/usr/lib/systemd/user" "$pkg/etc/xdg/autostart"
sed 's#^ExecStart=%h/\.local/lib/cardputer-ime/#ExecStart=/usr/lib/cardputer-ime/#' \
    "$here/fcitx5-cardputer.service" > "$pkg/usr/lib/systemd/user/fcitx5-cardputer.service"
sed "s#^Exec=.*#Exec=/usr/lib/cardputer-ime/fcitx5-cardputer-attach#" \
    "$here/fcitx5-cardputer-attach.desktop" > "$pkg/etc/xdg/autostart/fcitx5-cardputer-attach.desktop"
grep -qx 'ExecStart=/usr/lib/cardputer-ime/fcitx5-cardputer-run' \
    "$pkg/usr/lib/systemd/user/fcitx5-cardputer.service"
grep -qx 'Exec=/usr/lib/cardputer-ime/fcitx5-cardputer-attach' \
    "$pkg/etc/xdg/autostart/fcitx5-cardputer-attach.desktop"
chmod 0644 "$pkg/usr/lib/systemd/user/fcitx5-cardputer.service" \
    "$pkg/etc/xdg/autostart/fcitx5-cardputer-attach.desktop"

install -d "$pkg/usr/share/doc/$package"
cat > "$pkg/usr/share/doc/$package/copyright" <<'EOF'
Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/
Upstream-Name: launcher (CardputerZero), scripts/ime

Files: *
Copyright: 2026 M5Stack Technology CO LTD
License: MIT
EOF

install -d "$pkg/DEBIAN"
sed -e "s/@ENGINE@/$engine/g" "$here/debian/postinst" > "$pkg/DEBIAN/postinst"
install -m 0755 "$here/debian/prerm" "$pkg/DEBIAN/"
chmod 0755 "$pkg/DEBIAN/postinst"
if grep -q '@[A-Z_]*@' "$pkg/DEBIAN/postinst"; then
    echo "unreplaced placeholder in postinst" >&2
    exit 1
fi
printf '/etc/xdg/autostart/fcitx5-cardputer-attach.desktop\n' > "$pkg/DEBIAN/conffiles"
size=$(du -sk --exclude=DEBIAN "$pkg" | cut -f1)
cat > "$pkg/DEBIAN/control" <<EOF
Package: $package
Version: $version
Architecture: all
Maintainer: $maintainer
Installed-Size: $size
Depends: fcitx5, $engine_depends, dbus-user-session, systemd
Provides: $virtual
Conflicts: $virtual
Replaces: $virtual
Enhances: applaunch
Section: utils
Priority: optional
Description: Japanese input (fcitx5 + $engine_summary) for APPLaunch on CardputerZero
 Runs one fcitx5 for the account that runs APPLaunch (UID 1000) as the
 systemd user service fcitx5-cardputer.service, with $engine in its input
 method profile. APPLaunch and other cp0_lvgl apps use it for Japanese
 input; Ctrl+Space switches between Japanese and direct input.
 .
$engine_text
 .
 On a machine that also runs a desktop session, the same fcitx5 is shared
 with it: whichever starts first serves both. Only one of
 applaunch-fcitx5-mozc, -anthy and -skk can be installed.
EOF

find "$pkg" -exec touch -h -d "@$epoch" {} +
mkdir -p "$out"
deb=$out/${package}_${version}_all.deb
SOURCE_DATE_EPOCH=$epoch dpkg-deb --root-owner-group -Zxz --build "$pkg" "$deb" >/dev/null
echo "$deb"
