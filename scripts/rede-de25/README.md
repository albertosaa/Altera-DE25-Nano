# Rede temporária com duas DE25-Nano e um laptop Linux

O laptop acessa as duas placas pela conexão USB da placa 1. As placas mantêm o cabo Ethernet direto e os três equipamentos usam a sub-rede `192.168.8.0/24`.

## Diagrama de blocos

```mermaid
flowchart LR
    L["Laptop Linux<br/>enx022500000002<br/>192.168.8.1/24"]
    subgraph A["Alice (DE25-Nano 1)"]
        U["usb0"] --- B["Bridge Linux br0<br/>192.168.8.2/24"] --- E["eth0"]
    end
    D["Bob (DE25-Nano 2)<br/>eth0<br/>192.168.8.3/24"]
    L ---|"USB-C de dados"| U
    E ---|"Gigabit Ethernet"| D
```

A bridge encaminha quadros Ethernet entre as portas usb0 e eth0. O IPv4 da placa 1 pertence à br0. Para acessar a placa 2 pelo laptop, mantenha a placa 1 ligada e a bridge ativa. O Wi-Fi continua disponível no laptop. Os scripts não compartilham a Internet com as placas.

## Como iniciar após um reboot

Conecte as placas pelas portas RJ45. Ligue a porta USB de dados da placa 1 ao laptop com um cabo de dados. Aguarde o Linux iniciar. Os scripts estão em `scripts/rede-de25/` neste repositório. Copie cada script para seu equipamento. Os arquivos funcionam de forma independente.

**Use o console serial UART na placa 1.** A transferência do endereço de eth0 para br0 pode interromper a sessão SSH antes de o script terminar.

Execute os comandos no diretório de cada script. Se já estiver como root, omita `sudo`.

| Ordem | Equipamento | Comando | Resultado esperado |
| --- | --- | --- | --- |
| 1 | Bob (DE25-Nano 2) | `sudo sh placa2.sh` | eth0 com 192.168.8.3/24 |
| 2 | Alice (DE25-Nano 1), via UART | `sudo sh placa1.sh` | br0 com 192.168.8.2/24 e duas portas |
| 3 | Laptop | `sudo sh laptop.sh` | USB com 192.168.8.1/24 e testes das duas placas |

Se apenas uma placa reiniciar, repita o script dela. Se o enlace USB cair ou a interface reaparecer, execute novamente o script do laptop. Os scripts preservam endereços esperados já presentes.

## Requisitos e comportamento dos scripts

Use Linux com sh, iproute2, awk, acesso a /sys e privilégios de administrador. No laptop são necessários também ping e readlink. Confira `ip -br addr` e `ip route` nos três equipamentos. Reserve a sub-rede para este experimento.

### placa2.sh

Ativa eth0, atribui 192.168.8.3/24 se necessário e mostra a rota para o laptop. A consulta de rota é local e pode funcionar antes de o laptop estar conectado. O script para se eth0 já pertencer a uma interface mestre ou tiver um IPv4 inesperado.

### placa1.sh

Se `usb0` estiver ausente, o script tenta criar um gadget USB Ethernet ECM em ConfigFS, usando `libcomposite`, `usb_f_ecm` e o controlador `10b00000.usb`. Reutiliza o gadget `de25` compatível e recusa outros gadgets presentes. Isso exige os módulos e ConfigFS da imagem utilizada. Os MACs fixos são destinados a esta bancada, com apenas Alice ligada por USB ao laptop. Na imagem utilizada, o suporte à bridge foi compilado como módulo (`CONFIG_BRIDGE=m`).

O script aceita as interfaces sem IPv4 ou com os endereços da tabela. Verifica se as portas já pertencem a outra interface mestre e se uma eventual br0 possui portas inesperadas. Cria ou reutiliza a bridge, associa as portas e transfere a configuração IPv4.

| Interface | IPv4 inicial aceito, se presente | IPv4 final |
| --- | --- | --- |
| eth0 | 192.168.8.2/24 | Nenhum |
| usb0 | 192.168.8.4/24 | Nenhum |
| br0 | 192.168.8.2/24 | 192.168.8.2/24 |

Depois da configuração, use 192.168.8.2 para acessar a placa 1. O antigo endereço USB 192.168.8.4 deixa de responder.

### laptop.sh

A interface padrão é `enx022500000002`. Se o nome mudar, identifique a interface com `ip -br addr` e passe o nome como argumento. Por exemplo, se o Linux do laptop a identificar como usb0, execute `sudo sh laptop.sh usb0`.

O script verifica a origem USB e o enlace. Se a Ethernet física enp0s31f6 também tiver 192.168.8.1/24, remove esse endereço somente quando o estado operacional for `down`. Nos demais estados, interrompe a execução para evitar conflito.

Em seguida, verifica a rota para cada placa, envia três pings por destino quando a rota usa a USB e exibe a tabela de vizinhos. A mensagem de sucesso esperada é **As duas placas responderam pela USB.**

## Verificação e diagnóstico

No laptop, as duas rotas devem indicar a interface USB e a origem 192.168.8.1.

```sh
ip route get 192.168.8.2
ip route get 192.168.8.3
ping -c 3 192.168.8.2
ping -c 3 192.168.8.3
```

Na placa 1, confira se as duas portas estão associadas a br0. Com os enlaces ativos, espere o estado `forwarding` em ambas. Os dois últimos comandos exigem o utilitário bridge.

```sh
ip -br addr
ip link show master br0
bridge link
bridge fdb show br br0
```

Na placa 2, teste primeiro o cabo direto e depois o caminho até o laptop.

```sh
ping -c 3 192.168.8.2
ping -c 3 192.168.8.1
```

| Sintoma | O que verificar |
| --- | --- |
| Operation not permitted | Confira os privilégios com `id` e use root. |
| Falha ao criar a bridge | Na placa 1, tente `modprobe bridge` como root e repita o script. |
| usb0 ausente na placa 1 | Confira o gadget USB da imagem Linux, a porta e o cabo de dados. |
| IPv4 inesperado | Confira a identidade da placa e os endereços com `ip -br addr`. |
| Só a placa 1 responde | Confira o cabo RJ45, as portas da bridge e a rota de retorno na placa 2. |
| Rota fora da USB | Procure rotas concorrentes para 192.168.8.0/24 com `ip route`. |

## Desfazer a configuração

Os scripts não instalam serviços nem alteram arquivos de inicialização. Reiniciar restaura a configuração de boot de cada equipamento. Em caso de erro, alterações já executadas podem permanecer. Confira o estado antes de repetir o procedimento.

Para restaurar manualmente a placa 1 após uma execução completa, use a UART como root. Este bloco pressupõe que a bridge foi criada para o experimento e que os dois endereços iniciais da tabela estavam presentes.

```sh
ip link set usb0 nomaster
ip link set eth0 nomaster
ip link del br0 type bridge
ip addr add 192.168.8.2/24 dev eth0
ip addr add 192.168.8.4/24 dev usb0
ip -br addr
```

Na placa 2, mantenha o endereço se já existia antes. Se o script o adicionou e quiser removê-lo, execute `ip addr del 192.168.8.3/24 dev eth0` como root. No laptop, desconecte o USB antes de restaurar o endereço antigo da Ethernet física. Somente se ele tiver sido removido, use `sudo ip addr add 192.168.8.1/24 dev enp0s31f6`.

## Interferência do NetworkManager observada no ensaio

Os scripts foram preservados com o conteúdo usado na bancada; não desativam
automaticamente o gerenciamento das interfaces. No teste distribuído,
NetworkManager iniciou DHCP em `eth0` de Alice e a retirou de `br0`.
O SSH USB continuava disponível, mas Alice deixou de alcançar Bob.

Pela UART de **Alice**, antes de executar `placa1.sh`, se o NetworkManager estiver
ativo e gerenciando `eth0`, aplique o ajuste usado no ensaio:

```sh
sudo nmcli device set eth0 managed no
sudo sh placa1.sh
```

Se a bridge já estiver configurada e apenas `eth0` tiver saído dela:

```sh
sudo nmcli device set eth0 managed no
sudo ip link set dev eth0 master br0
sudo ip link set dev eth0 up
```

Não é um perfil permanente. Após reiniciar ou reativar o gerenciamento, confira
novamente as portas. Ao desfazer esta configuração, só retorne `eth0` ao
NetworkManager (`sudo nmcli device set eth0 managed yes`) se ele a gerenciava
antes; isso pode iniciar DHCP. Use a UART durante a mudança.

Veja o [guia de rede](../../docs/REDE_LOCAL_DUAS_DE25_NANO.md) para os comandos
manuais, o diagrama e a reversão, e o [experimento distribuído](../../docs/GUIA_DISTRIBUTED_MATRIX_14x14.md)
para os papéis Alice/Bob e o teste físico. A preparação de rede não carrega o
bitstream nem inicia os programas de multiplicação.
