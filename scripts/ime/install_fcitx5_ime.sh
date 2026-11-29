#!/bin/sh
# SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
# SPDX-License-Identifier: MIT
#
# Installs fcitx5 + a Japanese engine on a CardputerZero and starts it as a
# systemd user service next to APPLaunch.
#
# The service runs ONE fcitx5 for the user session, shared with a desktop
# session on the same machine (Raspberry Pi OS desktop, labwc / X11):
#   - started first, it serves APPLaunch and is attached to the desktop at
#     login by fcitx5-cardputer-attach (XDG autostart);
#   - if the desktop's own fcitx5 (im-config) runs first, APPLaunch uses that
#     one and the service stands by until it exits.
# An existing ~/.config/fcitx5/profile is kept; the engine is only added.
#
# APPLaunch runs as a user service of the UID 1000 account. That account is
# created as "pi" by pi-gen and renamed by LaunchWizard / Raspberry Pi Imager,
# so its name differs per device. Run this script either
#   - as that user (over SSH):   sh install_fcitx5_ime.sh [mozc|anthy|skk]
#   - or as root (adb shell):     sh install_fcitx5_ime.sh [mozc|anthy|skk]
# In both cases fcitx5 is configured for the UID 1000 account.
#
# mozc  : best conversion, heaviest (mozc_server stays resident)
# anthy : lighter, phrase conversion
# skk   : lightest, SKK-style input (different key operation)

set -eu

engine=${1:-mozc}
case "$engine" in
mozc) packages="fcitx5-mozc" ;;
anthy) packages="fcitx5-anthy" ;;
skk) packages="fcitx5-skk skkdic" ;;
*)
    echo "usage: $0 [mozc|anthy|skk]" >&2
    exit 2
    ;;
esac

here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
unit=fcitx5-cardputer.service
uid=1000

entry=$(getent passwd "$uid" || true)
if [ -z "$entry" ]; then
    echo "!!  No UID $uid account found (APPLaunch runs as that user)." >&2
    exit 1
fi
user=$(printf '%s' "$entry" | cut -d: -f1)
home=$(printf '%s' "$entry" | cut -d: -f6)
runtime_dir=/run/user/$uid

if [ "$(id -u)" -eq 0 ]; then
    as_root() { "$@"; }
    as_user() {
        runuser -u "$user" -- env HOME="$home" XDG_RUNTIME_DIR="$runtime_dir" \
            DBUS_SESSION_BUS_ADDRESS="unix:path=$runtime_dir/bus" "$@"
    }
elif [ "$(id -u)" -eq "$uid" ]; then
    as_root() { sudo "$@"; }
    as_user() { "$@"; }
else
    echo "!!  Run as '$user' (UID $uid) or as root; current user is $(id -un)." >&2
    exit 1
fi
echo "==> Target account: $user (UID $uid, home $home)"

echo "==> Installing fcitx5 and $engine"
as_root apt-get update
# --no-install-recommends keeps GTK/Qt front-ends and config GUIs off the
# 512 MB device; dbus-user-session provides the per-user session bus.
# shellcheck disable=SC2086
as_root apt-get install -y --no-install-recommends fcitx5 $packages dbus-user-session

if [ ! -S "$runtime_dir/bus" ]; then
    echo "!!  $runtime_dir/bus does not exist: the user session bus is not running."
    echo "!!  If dbus-user-session was just installed, reboot and run this script again."
    exit 1
fi

lib_dir="$home/.local/lib/cardputer-ime"
as_user systemctl --user stop "$unit" 2>/dev/null || true
as_user mkdir -p "$home/.config/fcitx5" "$home/.config/systemd/user" \
    "$home/.config/autostart" "$lib_dir"

name_owned()
{
    as_user busctl --user call org.freedesktop.DBus /org/freedesktop/DBus \
        org.freedesktop.DBus NameHasOwner s org.fcitx.Fcitx5 2>/dev/null | grep -q true
}

profile="$home/.config/fcitx5/profile"
if [ -f "$profile" ] && grep -qx "Name=$engine" "$profile"; then
    echo "==> $profile already lists $engine; keeping it"
elif name_owned; then
    # fcitx5 rewrites the profile when it exits, so an edit now would be lost.
    echo "!!  Another fcitx5 (the desktop's) is running: not editing $profile."
    echo "!!  Add \"$engine\" with fcitx5-configtool, or log out of the desktop and run this again."
elif [ -f "$profile" ]; then
    echo "==> Adding $engine to $profile (backup: profile.bak)"
    as_user cp "$profile" "$profile.bak"
    items=$(grep -c '^\[Groups/0/Items/[0-9]*\]$' "$profile" || true)
    as_user sh -c 'printf "\n[Groups/0/Items/%s]\nName=%s\nLayout=\n" "$2" "$3" >> "$1"' \
        sh "$profile" "${items:-0}" "$engine"
else
    echo "==> Writing $profile (keyboard-us + $engine)"
    as_user sh -c 'cat > "$1"' sh "$profile" <<EOF
[Groups/0]
Name=Default
Default Layout=us
DefaultIM=$engine

[Groups/0/Items/0]
Name=keyboard-us
Layout=

[Groups/0/Items/1]
Name=$engine
Layout=

[GroupOrder]
0=Default
EOF
fi

echo "==> Installing $unit, its helpers and the desktop autostart entry"
# Read by the calling shell, so it also works when the script lives in /root.
for helper in fcitx5-cardputer-run fcitx5-cardputer-attach; do
    as_user sh -c 'cat > "$1" && chmod 0755 "$1"' sh "$lib_dir/$helper" < "$here/$helper"
done
as_user sh -c 'cat > "$1"' sh "$home/.config/systemd/user/$unit" < "$here/$unit"
as_user sh -c 'cat > "$1"' sh "$home/.config/autostart/fcitx5-cardputer-attach.desktop" \
    < "$here/fcitx5-cardputer-attach.desktop"
as_user systemctl --user daemon-reload
as_user systemctl --user enable "$unit"
as_user systemctl --user restart "$unit"

printf '==> Waiting for org.fcitx.Fcitx5 '
for _ in 1 2 3 4 5 6 7 8 9 10; do
    if as_user busctl --user status org.fcitx.Fcitx5 >/dev/null 2>&1; then
        echo "ok"
        echo "==> Restarting APPLaunch"
        as_user systemctl --user restart APPLaunch.service || true
        service_pid=$(as_user systemctl --user show -p MainPID --value "$unit" 2>/dev/null || true)
        owner_pid=$(as_user busctl --user status org.fcitx.Fcitx5 2>/dev/null | sed -n 's/^PID=//p')
        if [ -n "$owner_pid" ] && [ "$owner_pid" != "$service_pid" ]; then
            echo "==> The desktop's own fcitx5 serves this session; $unit stands by."
        fi
        echo "Done. In a text field press Ctrl+Space to switch to Japanese."
        echo "A desktop session that is already running is attached at its next login."
        exit 0
    fi
    printf '.'
    sleep 1
done
echo
echo "!!  fcitx5 did not appear on the session bus. Check:"
echo "      journalctl --user -u $unit -b     (as $user)"
exit 1
