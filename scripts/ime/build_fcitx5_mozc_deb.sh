#!/bin/sh
# SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
# SPDX-License-Identifier: MIT
#
# Builds applaunch-fcitx5-mozc_<version>_all.deb: the shared fcitx5 + mozc
# setup of install_fcitx5_ime.sh as a package. apt pulls in fcitx5,
# fcitx5-mozc and dbus-user-session; postinst configures the UID 1000 account.
#
#   sh scripts/ime/build_fcitx5_mozc_deb.sh <version> [output-dir]
#
# Install on the device (keeps the GTK/Qt front-ends and config GUI off it):
#   sudo apt install --no-install-recommends ./applaunch-fcitx5-mozc_<version>_all.deb

set -eu
umask 022

if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
    echo "usage: $0 <version> [output-dir]" >&2
    exit 2
fi
version=$1
out=${2:-.}
package=applaunch-fcitx5-mozc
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
install -m 0755 "$here/debian/postinst" "$here/debian/prerm" "$pkg/DEBIAN/"
printf '/etc/xdg/autostart/fcitx5-cardputer-attach.desktop\n' > "$pkg/DEBIAN/conffiles"
size=$(du -sk --exclude=DEBIAN "$pkg" | cut -f1)
cat > "$pkg/DEBIAN/control" <<EOF
Package: $package
Version: $version
Architecture: all
Maintainer: $maintainer
Installed-Size: $size
Depends: fcitx5, fcitx5-mozc, dbus-user-session, systemd
Enhances: applaunch
Section: utils
Priority: optional
Description: Japanese input (fcitx5 + mozc) for APPLaunch on CardputerZero
 Runs one fcitx5 for the account that runs APPLaunch (UID 1000) as the
 systemd user service fcitx5-cardputer.service, with mozc in its input
 method profile. APPLaunch and other cp0_lvgl apps use it for Japanese
 input; Ctrl+Space switches between Japanese and direct input.
 .
 On a machine that also runs a desktop session, the same fcitx5 is shared
 with it: whichever starts first serves both.
EOF

find "$pkg" -exec touch -h -d "@$epoch" {} +
mkdir -p "$out"
deb=$out/${package}_${version}_all.deb
SOURCE_DATE_EPOCH=$epoch dpkg-deb --root-owner-group -Zxz --build "$pkg" "$deb" >/dev/null
echo "$deb"
