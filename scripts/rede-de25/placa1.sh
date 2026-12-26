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
# DE25-Nano 1. Executar pela UART como root. Configuração temporária.
gadget() (
    udc=10b00000.usb
    cfg=/sys/kernel/config
    [ -d "/sys/class/udc/$udc" ] || erro "UDC $udc ausente."
    echo "Preparando USB Ethernet ECM..."
    modprobe libcomposite
    modprobe usb_f_ecm
    if ! grep -qs " $cfg configfs " /proc/mounts; then
        mount -t configfs none "$cfg"
    fi
    cd "$cfg/usb_gadget" || erro "ConfigFS USB indisponível."
    for outro in */UDC; do
        [ -f "$outro" ] || continue
        [ "$outro" = de25/UDC ] || erro "Outro gadget presente: $outro. Confira antes de continuar."
    done
    mkdir -p de25
    cd de25
    if [ -n "$(cat UDC)" ]; then
        [ "$(cat UDC)" = "$udc" ] || erro "UDC diferente em uso."
        exit 0
    fi
    # Identificadores para uso local em bancada.
    echo 0x1d6b > idVendor
    echo 0x0104 > idProduct
    echo 0x0200 > bcdUSB
    mkdir -p strings/0x409 configs/c.1/strings/0x409
    echo DE250001 > strings/0x409/serialnumber
    echo Terasic > strings/0x409/manufacturer
    echo "DE25 USB Ethernet" > strings/0x409/product
    echo ECM > configs/c.1/strings/0x409/configuration
    f=functions/ecm.usb0
    link=configs/c.1/ecm.usb0
    mkdir -p "$f"
    if [ ! -L "$link" ]; then
        echo 02:25:00:00:00:01 > "$f/dev_addr"
        echo 02:25:00:00:00:02 > "$f/host_addr"
        ln -s "$PWD/$f" "$link"
    fi
    echo "$udc" > UDC
)
verificar eth0 192.168.8.2/24
if ! existe usb0; then
    gadget
    for espera in 1 2 3 4 5; do
        existe usb0 && break
        sleep 1
    done
fi
verificar usb0 192.168.8.4/24
for p in eth0 usb0; do
    if [ -L "/sys/class/net/$p/master" ]; then
        [ -d "/sys/class/net/br0/brif/$p" ] || erro "$p pertence a outra interface mestre."
    fi
done
if existe br0; then
    [ -d /sys/class/net/br0/bridge ] || erro "br0 não é uma bridge."
    verificar br0 192.168.8.2/24
    for porta in /sys/class/net/br0/brif/*; do
        [ -e "$porta" ] || continue
        case "$porta" in */eth0|*/usb0) ;; *) erro "Porta inesperada $porta";; esac
    done
else
    ip link add name br0 type bridge
fi
for p in eth0 usb0; do
    [ -d "/sys/class/net/br0/brif/$p" ] || ip link set dev "$p" master br0
    ip link set dev "$p" up
done
if tem eth0 192.168.8.2/24; then ip addr del 192.168.8.2/24 dev eth0; fi
if tem usb0 192.168.8.4/24; then ip addr del 192.168.8.4/24 dev usb0; fi
ativar br0 192.168.8.2/24
# Conferir as duas portas, inclusive após uma configuração parcial.
for tentativa in 1 2 3; do
    sleep 1
    faltam=0
    for p in eth0 usb0; do
        if [ ! -d "/sys/class/net/br0/brif/$p" ]; then
            faltam=1
            [ ! -L "/sys/class/net/$p/master" ] || erro "$p mudou de mestre."
            [ "$tentativa" != 3 ] || erro "$p saiu de br0 repetidamente. Confira o gerenciador de rede."
            echo "Reassociando $p a br0..."
            ip link set dev "$p" master br0
            ip link set dev "$p" up
        fi
    done
    [ "$faltam" = 0 ] && [ "$tentativa" != 1 ] && break
done
ip -br addr
ip link show master br0
if command -v bridge >/dev/null; then bridge link; fi
tem br0 192.168.8.2/24 || erro "IPv4 ausente em br0."
for p in eth0 usb0; do
    dados=$(ip -o -4 addr show dev "$p")
    [ -z "$dados" ] || erro "$p voltou a receber IPv4. Confira o gerenciador de rede."
done
for espera in 1 2 3 4 5; do
    pendentes=""
    for p in eth0 usb0; do
        estado=$(cat "/sys/class/net/br0/brif/$p/state") || erro "$p ausente na bridge."
        [ "$estado" = 3 ] || pendentes="$pendentes $p"
    done
    if [ -z "$pendentes" ]; then
        echo "br0 192.168.8.2/24: eth0 e usb0 em forwarding. Teste os pings pelo laptop."
        exit 0
    fi
    sleep 1
done
echo "Sem forwarding em:$pendentes. Confira os cabos, o laptop e bridge link." >&2
exit 2
