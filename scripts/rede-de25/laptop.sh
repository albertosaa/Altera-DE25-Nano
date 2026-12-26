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
usb=${1:-enx022500000002}
case "$usb" in *[!A-Za-z0-9_.-]*|enp0s31f6) erro "Confira o nome da interface USB.";; esac
verificar "$usb" 192.168.8.1/24
case "$(readlink -f "/sys/class/net/$usb/device")" in
    */usb[0-9]*/*) ;;
    *) erro "$usb não foi reconhecida como dispositivo USB.";;
esac
[ "$(cat "/sys/class/net/$usb/operstate")" = up ] || ip link set dev "$usb" up
sleep 1
[ "$(cat "/sys/class/net/$usb/carrier")" = 1 ] || erro "Sem enlace USB."
if existe enp0s31f6 && tem enp0s31f6 192.168.8.1/24; then
    [ "$(cat /sys/class/net/enp0s31f6/operstate)" = down ] || erro "Ethernet física em uso com o mesmo IP."
    ip addr del 192.168.8.1/24 dev enp0s31f6
    echo "Removido 192.168.8.1/24 da Ethernet física inativa."
fi
ativar "$usb" 192.168.8.1/24
resultado=0
for destino in 192.168.8.2 192.168.8.3; do
    rota=$(ip -4 route get "$destino")
    echo "$rota"
    case " $rota " in
        *" dev $usb "*) ping -c 3 -W 2 "$destino" || resultado=1 ;;
        *) echo "Rota fora da USB para $destino." >&2; resultado=1 ;;
    esac
done
ip neigh show dev "$usb"
[ "$resultado" = 0 ] || erro "Confira as rotas, os cabos e bridge link na placa 1."
echo "As duas placas responderam pela USB."
