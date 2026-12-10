#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 XLab42
# SPDX-License-Identifier: MIT
#
# Proxmark 5 over Wi-Fi, with the CardputerZero as the access point. Run by the app
# (installed to /usr/share/cardpmzero/scripts/pm5-wifi.sh); also usable by hand.
#
#   pm5-wifi.sh setup <client> <port>   hotspot on, then tell the PM5 (over <port>, e.g.
#                                       ble:<address> or /dev/ttyACM0) to join it
#   pm5-wifi.sh up                      hotspot on
#   pm5-wifi.sh down                    hotspot off (NetworkManager then rejoins home Wi-Fi)
#   pm5-wifi.sh status                  hotspot and PM5 state
#
# The hotspot is a NetworkManager profile, "cardpmzero-hotspot": 2.4 GHz, WPA2, shared
# IPv4 (the CardputerZero is 10.42.0.1 and hands out addresses). Its name and password
# live in ~/.config/cardpmzero/pm5_wifi.conf (mode 600, created on the first setup), with
# the PM5's address once it has joined. The password is never printed. The PM5 keeps the
# network on its BWM and rejoins by itself whenever the hotspot is up.
#
# No sudo: NetworkManager lets a local, active session of a sudo/netdev user do this.
# A process outside that session (e.g. over SSH) goes through `systemd-run --user`.

set -u

CON=cardpmzero-hotspot
CONF_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/cardpmzero"
CONF="$CONF_DIR/pm5_wifi.conf"
IFACE=wlan0
PM5_TCP_PORT=18888

say()  { printf '[+] %s\n' "$*"; }
info() { printf '[=] %s\n' "$*"; }
warn() { printf '[!] %s\n' "$*"; }
fail() { printf '[!!] %s\n' "$*"; exit 1; }
strip_ansi() { sed 's/\x1b\[[0-9;]*m//g'; }

# nmcli with NetworkManager's local-session rights.
NM_VIA=""
nm() {
    if [ -z "$NM_VIA" ]; then
        if nmcli -t -f PERMISSION,VALUE general permissions 2>/dev/null |
                grep -qx 'org.freedesktop.NetworkManager.wifi.share.protected:yes'; then
            NM_VIA=direct
        else
            NM_VIA=user-manager
        fi
    fi
    if [ "$NM_VIA" = direct ]; then
        nmcli "$@"
    else
        timeout 60 systemd-run --user --quiet --wait --pipe nmcli "$@"
    fi
}

conf_get() { sed -n "s/^$1=//p" "$CONF" 2>/dev/null | head -1; }
conf_set() {
    local key=$1 value=$2 tmp
    tmp=$(mktemp "$CONF_DIR/.pm5_wifi.XXXXXX") || return 1
    grep -v "^$key=" "$CONF" > "$tmp" 2>/dev/null
    printf '%s=%s\n' "$key" "$value" >> "$tmp"
    chmod 600 "$tmp" && mv "$tmp" "$CONF"
}

ensure_conf() {
    mkdir -p "$CONF_DIR"
    if [ -z "$(conf_get ssid)" ] || [ -z "$(conf_get password)" ]; then
        local suffix password
        suffix=$(tr -d ':' < "/sys/class/net/$IFACE/address" 2>/dev/null | tail -c 5 | tr a-f A-F)
        password=$(tr -dc 'A-Za-z0-9' < /dev/urandom | head -c 16)
        (umask 077; printf 'ssid=CardPMZero-%s\npassword=%s\n' "${suffix:-0000}" "$password" > "$CONF")
        say "New hotspot name and password created"
    fi
    chmod 600 "$CONF"
}

hotspot_ip() { ip -4 -o addr show dev "$IFACE" 2>/dev/null | awk '{print $4}' | cut -d/ -f1 | head -1; }
hotspot_active() {
    [ "$(nm -t -f GENERAL.CONNECTION device show "$IFACE" 2>/dev/null | cut -d: -f2-)" = "$CON" ]
}

hotspot_up() {
    ensure_conf
    local ssid password
    ssid=$(conf_get ssid); password=$(conf_get password)
    nm radio wifi on >/dev/null 2>&1
    if ! nm -t -f NAME connection show 2>/dev/null | grep -qx "$CON"; then
        info "Creating the hotspot profile ($ssid)"
        nm connection add type wifi ifname "$IFACE" con-name "$CON" autoconnect no ssid "$ssid" \
            802-11-wireless.mode ap 802-11-wireless.band bg \
            ipv4.method shared ipv6.method disabled \
            wifi-sec.key-mgmt wpa-psk wifi-sec.psk "$password" \
            wifi-sec.proto rsn wifi-sec.pairwise ccmp wifi-sec.group ccmp wifi-sec.pmf disable \
            >/dev/null 2>&1 || fail "Could not create the hotspot profile (NetworkManager refused)."
    else
        # Keep the profile in step with the config file (e.g. after editing it by hand).
        nm connection modify "$CON" 802-11-wireless.ssid "$ssid" wifi-sec.psk "$password" >/dev/null 2>&1
    fi
    if hotspot_active; then
        say "Hotspot $ssid is on ($(hotspot_ip))"
        return 0
    fi
    info "Starting hotspot $ssid (home Wi-Fi pauses while it is on)"
    local out
    out=$(nm connection up "$CON" 2>&1) || fail "Hotspot did not start: $(echo "$out" | tail -1)"
    for _ in 1 2 3 4 5; do
        [ -n "$(hotspot_ip)" ] && break
        sleep 1
    done
    say "Hotspot $ssid is on ($(hotspot_ip))"
}

hotspot_down() {
    if hotspot_active; then
        nm connection down "$CON" >/dev/null 2>&1 || fail "Could not stop the hotspot."
        say "Hotspot off (Wi-Fi goes back to its usual network)"
    else
        info "Hotspot is already off"
    fi
}

# MAC of an address in the kernel's neighbour table (empty if unknown).
mac_of() { awk -v ip="$1" '$1 == ip && $3 != "0x0" {print $4}' /proc/net/arp; }

setup() {
    local client=$1 port=$2
    [ -x "$client" ] || fail "Proxmark client not found: $client"
    hotspot_up
    local ssid password
    ssid=$(conf_get ssid); password=$(conf_get password)

    info "Asking the PM5 to join $ssid (takes ~15 s)"
    local out ip="" try
    for try in 1 2 3; do
        out=$(timeout 75 "$client" -p "$port" -f -c "hw bwm wifi --ssid $ssid --pwd $password" 2>&1 |
              strip_ansi | sed "s/$password/***/g")
        ip=$(echo "$out" | grep -o -E '(connected, IP|on WiFi at) [0-9.]+' | grep -o -E '[0-9.]+$' | head -1)
        [ -n "$ip" ] && break
        echo "$out" | grep -E '^\[(!|!!|-)\]' | grep -v -i hint | tail -2
        warn "No answer yet (try $try of 3)"
        sleep 4
    done
    if [ -z "$ip" ]; then
        # The join can report late (DHCP lease still in flight): ask once more.
        sleep 6
        out=$(timeout 40 "$client" -p "$port" -f -c "hw bwm wifi --status" 2>&1 | strip_ansi)
        ip=$(echo "$out" | grep -o -E 'connected, IP [0-9.]+' | grep -o -E '[0-9.]+$' | head -1)
    fi
    [ -n "$ip" ] || fail "The PM5 did not join. Keep it close, check it is on, and try again."

    conf_set pm5_ip "$ip"
    # Let the kernel learn its MAC, so the app can find it again if the address changes.
    ping -c 1 -W 2 "$ip" >/dev/null 2>&1
    local mac
    mac=$(mac_of "$ip")
    [ -n "$mac" ] && conf_set pm5_mac "$mac"
    say "PM5 is on Wi-Fi at $ip"
    say "Pick \"Proxmark 5 (Wi-Fi)\" on the device list. The PM5 rejoins by itself"
    say "whenever it is on and the hotspot is up."
}

status() {
    if [ ! -s "$CONF" ]; then
        info "Not set up yet: run Set up & connect Wi-Fi from Proxmark 5 (BLE)."
        return 0
    fi
    local ip mac
    ip=$(conf_get pm5_ip); mac=$(conf_get pm5_mac)
    if hotspot_active; then
        say "Hotspot $(conf_get ssid) is on ($(hotspot_ip))"
    else
        info "Hotspot $(conf_get ssid) is off"
    fi
    if [ -n "$ip" ]; then
        ping -c 1 -W 2 "$ip" >/dev/null 2>&1 &&
            say "PM5 answers at $ip (port $PM5_TCP_PORT)" ||
            warn "PM5 not answering at $ip (off, or not joined yet)"
    else
        info "No PM5 address saved yet"
    fi
    [ -n "$mac" ] && info "PM5 Wi-Fi MAC $mac"
    return 0
}

case "${1:-}" in
    setup)  [ $# -ge 3 ] || fail "usage: $0 setup <client> <port>"; setup "$2" "$3" ;;
    up)     hotspot_up ;;
    down)   hotspot_down ;;
    status) status ;;
    *)      echo "usage: $0 setup <client> <port> | up | down | status"; exit 2 ;;
esac
