#!/bin/sh
set -eu
erro() { echo "Erro: $*" >&2; exit 1; }
[ "$(id -u)" = 0 ] || erro "Execute como root."
existe() { [ -d "/sys/class/net/$1" ]; }
verificar() {
    existe "$1" || erro "Interface $1 ausente. Confira ip -br addr e os cabos."
    dados=$(ip -o -4 addr show dev "$1")
    for addr in $(echo "$dados" | awk '{print $4}'); do
        [ "$addr" = "$2" ] || erro "IPv4 inesperado em $1 ($addr). Confira antes de continuar."
    done
}
tem() { ip -o -4 addr show dev "$1" | awk -v a="$2" '$4==a {ok=1} END{exit !ok}'; }
ativar() {
    ip link set dev "$1" up
    tem "$1" "$2" || ip addr add "$2" dev "$1"
    ip -4 addr show dev "$1"
}
verificar eth0 192.168.8.3/24
[ ! -L /sys/class/net/eth0/master ] || erro "eth0 já tem mestre. Confira a placa."
ativar eth0 192.168.8.3/24
ip route get 192.168.8.1
