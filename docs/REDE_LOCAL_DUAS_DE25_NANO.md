# Rede local temporária: laptop, Alice e Bob

Configuração usada no [experimento DistributedMatrix14x14](GUIA_DISTRIBUTED_MATRIX_14x14.md).
Placa 1 corresponde a **Alice**; placa 2 corresponde a **Bob**.
Documento incorporado de `/tmp/de25-rede-temporaria.md`; os scripts utilizados
foram preservados em [scripts/rede-de25](../scripts/rede-de25/README.md).

![Rede local das duas placas](../img/distributed14x14/rede.svg)

*Figura 1 — O laptop acessa Alice e Bob pela USB Ethernet de Alice. O tráfego de
cálculo Alice–Bob percorre o cabo RJ45; a ponte Linux encaminha quadros de camada 2.
USB-Blaster/JTAG programa a FPGA e UART fornece o console; essas conexões não
substituem a USB de dados indicada no diagrama.*

Mantenha o cabo Ethernet direto entre as placas. Ligue o laptop à porta USB-C de dados da placa 1 com um cabo de dados. Use a UART separada para configurar a placa 1, pois a mudança interrompe o SSH. A bridge Linux encaminha quadros entre USB e Ethernet. Não é preciso alterar a rota padrão do Wi-Fi, ativar NAT ou configurar encaminhamento IP.

| Equipamento | Interface | IPv4 final |
| --- | --- | --- |
| Laptop | `enx022500000002` (USB, nome pode variar) | 192.168.8.1/24 |
| Placa 1 | `br0` com portas `eth0` e `usb0` | 192.168.8.2/24 |
| Placa 2 | `eth0` | 192.168.8.3/24 |

## Scripts para repetir a configuração

Execute cada script no equipamento correspondente, como root. Copie os scripts
para as placas por um acesso já disponível antes de mudar a rede. Em Alice,
use o console UART, pois mover o IPv4 para a ponte pode interromper SSH.

| Ordem | Equipamento | Comando no diretório do script |
| --- | --- | --- |
| 1 | Bob | `sudo sh placa2.sh` |
| 2 | Alice, via UART | `sudo sh placa1.sh` |
| 3 | Laptop | `sudo sh laptop.sh` |

No laptop, a partir da raiz do repositório, use
`sudo sh scripts/rede-de25/laptop.sh`. Se necessário, informe a interface USB
como argumento. Os scripts conferem IPv4 inesperados e associação a outras
interfaces mestre antes de prosseguir. Alterações anteriores a um erro podem
permanecer; confira o estado antes de repetir.

O script de Alice tenta criar `usb0` via gadget ECM caso ela esteja ausente;
o procedimento manual abaixo pressupõe o gadget já disponível.
Consulte os [requisitos completos dos scripts](../scripts/rede-de25/README.md).
A configuração é temporária: não instala serviços nem perfis persistentes.

### NetworkManager: ajuste necessário na bancada validada

No ensaio físico, NetworkManager tentava DHCP em `eth0` de Alice e a retirava
de `br0`. A portadora continuava ativa, mas o ping para Bob falhava. Pela UART
de Alice, se esse gerenciamento estiver ativo, aplique antes do script:

```bash
sudo nmcli device set eth0 managed no
sudo sh placa1.sh
```

Para recuperar uma ponte existente sem recriá-la, o ajuste aplicado foi:

```bash
sudo nmcli device set eth0 managed no
sudo ip link set dev eth0 master br0
sudo ip link set dev eth0 up
ip link show master br0
```

Os scripts originais foram guardados sem alterações e não executam `nmcli`.
Esse ajuste também não cria um perfil permanente. Os dois membros esperados
são `eth0` e `usb0`; o IPv4 de Alice pertence somente a `br0`.

## Conferir o estado antes de começar

Em cada equipamento, execute `ip -br addr` e `ip route`. Na placa 1 observada, o Linux 6.12.11 já oferece Ethernet USB em `usb0` e suporte a bridge como módulo (`CONFIG_BRIDGE=m`). Se faltar `usb0`, confira o cabo, a porta e a configuração do gadget antes de prosseguir.

**Se br0 já estiver ativa com 192.168.8.2/24, pule a criação e confira as portas.** Os comandos abaixo pressupõem o estado inicial observado. Execute um por vez e pare em caso de erro.

## Placa 1 pelo console UART

Como root (`sudo -i`, se disponível), crie a bridge antes de remover qualquer endereço. Se ela já existir e estiver vazia, pule a primeira linha.

```bash
ip link add name br0 type bridge
ip link show br0
```

Se aparecer `Operation not permitted`, confira os privilégios com `id`. Se necessário, carregue o módulo com `modprobe bridge` e repita a criação. Só prossiga quando a bridge existir.

```bash
ip addr del 192.168.8.2/24 dev eth0
ip addr del 192.168.8.4/24 dev usb0
ip link set eth0 master br0
ip link set usb0 master br0
ip link set eth0 up
ip link set usb0 up
ip link set br0 up
ip addr add 192.168.8.2/24 dev br0
```

Confira as portas com os dois cabos conectados.

```bash
ip -br addr
bridge link
ip route
```

Espere ver `master br0` e `state forwarding` em ambas as portas. O IPv4 da placa deve ficar somente em `br0`. Endereços IPv6 locais ao enlace podem permanecer.

## Laptop e placa 2

No laptop observado, a Ethernet física inativa e a USB tinham o mesmo IPv4. **Somente se essa duplicação ainda existir** e a Ethernet física estiver fora de uso, remova o endereço dela.

```bash
sudo ip addr del 192.168.8.1/24 dev enp0s31f6
```

A interface USB já tinha o endereço correto. Em outro laptop, ajuste o nome e execute o bloco seguinte apenas se o endereço estiver ausente e livre.

```bash
sudo ip link set enx022500000002 up
sudo ip addr add 192.168.8.1/24 dev enx022500000002
```

Na placa 2, mantenha `192.168.8.3/24` em `eth0`. Se a interface estiver sem IPv4, configure como root.

```bash
ip link set eth0 up
ip addr add 192.168.8.3/24 dev eth0
```

## Validar

No laptop, confira se a rota usa a USB e teste as duas placas.

```bash
ip route get 192.168.8.3
ping -c 5 192.168.8.2
ping -c 5 192.168.8.3
ip neigh show dev enx022500000002
```

Na placa 2, teste a placa 1 e o caminho de volta ao laptop.

```bash
ping -c 5 192.168.8.2
ping -c 5 192.168.8.1
```

Se apenas a placa 1 responder ao laptop, confira o enlace Ethernet, as portas em `bridge link` e os MACs aprendidos com `bridge fdb show br br0` na placa 1. Confira também a rota de retorno na placa 2 com `ip route get 192.168.8.1`.

## Desfazer

Os comandos alteram apenas o estado em execução. Para restaurar a configuração inicial da placa 1 sem reiniciar, use a UART como root após a configuração completa.

```bash
ip link set usb0 nomaster
ip link set eth0 nomaster
ip link del br0 type bridge
ip addr add 192.168.8.2/24 dev eth0
ip addr add 192.168.8.4/24 dev usb0
ip -br addr
```

No laptop, antes de reutilizar 192.168.8.1/24 na Ethernet física, desconecte o USB e confira as rotas. Se necessário, restaure o endereço com `sudo ip addr add 192.168.8.1/24 dev enp0s31f6`. Nenhum arquivo de inicialização precisa ser alterado.

Se desativou o gerenciamento de `eth0` pelo NetworkManager e deseja restaurar
o estado anterior, use `sudo nmcli device set eth0 managed yes` em Alice pela
UART, apenas se a interface era gerenciada antes. Isso pode iniciar DHCP.
