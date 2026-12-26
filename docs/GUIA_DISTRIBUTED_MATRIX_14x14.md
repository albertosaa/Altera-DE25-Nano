# DistributedMatrix14x14 — Alice e Bob em duas DE25-Nano

Novo projeto no mesmo repositório, preservando os exemplos 2×2 e 7×7.
Objetivo: multiplicar matrizes inteiras 14×14 distribuindo o trabalho entre duas
FPGAs e comparar todos os 196 resultados com uma referência no ARM de Alice.

## 1. Papéis, dados e divisão do cálculo

| Nó | IP Ethernet | Programa | Responsabilidade |
| --- | --- | --- | --- |
| Alice, master | `192.168.8.2/24` | `alice` | Gera dados, coordena, calcula metade, reúne e verifica |
| Bob, slave | `192.168.8.3/24` | `bob` | Recebe trabalho, calcula metade e devolve resultados |

Cada execução de Alice gera A e B em `/dev/urandom`, com entradas uniformes
signed de 16 bits em **[-32768, 32767]**. `--seed NUMERO` permite um ensaio
determinístico para reproduzir erros. Os resultados e as somas de blocos usam
64 bits com sinal. As matrizes não são impressas.

Particionamento em quatro blocos 7×7 por matriz:

```text
A = [ A00 A01 ]    B = [ B00 B01 ]
    [ A10 A11 ]        [ B10 B11 ]

C00 = A00 B00 + A01 B10       C01 = A00 B01 + A01 B11
C10 = A10 B00 + A11 B10       C11 = A10 B01 + A11 B11
```

São oito multiplicações 7×7, correspondentes aos 2.744 produtos escalares
da multiplicação convencional 14×14. A execução usa duas rodadas:

| Rodada | Alice, unidade 0 | Alice, unidade 1 | Bob, unidade 0 | Bob, unidade 1 |
| --- | --- | --- | --- | --- |
| 0 | A00 B00 | A00 B01 | A10 B00 | A10 B01 |
| 1 | A01 B10 | A01 B11 | A11 B10 | A11 B11 |

Alice soma as parcelas de C00/C01. Bob soma as parcelas de C10/C11 e envia
suas 98 entradas finais em 64 bits. Alice monta C e compara elemento a elemento.

## 2. Por que o circuito é diferente do 7×7 anterior?

O circuito anterior consumia 147 DSPs por multiplicador 7×7. Duas cópias
exigiriam 294 DSPs, acima dos 188 disponíveis por FPGA.

Aqui cada unidade tem **49 multiplicadores**, um por posição de saída.
Para cada k=0..6, um ciclo registra produtos e o seguinte acumula as 49 somas.
Assim duas unidades por FPGA operam simultaneamente, com 98 produtos ativos
por etapa de multiplicação, e terminam em **14 ciclos por rodada**.

Há um controlador compartilhado: ambas recebem o mesmo START na mesma borda.
Não há alternância de uma única unidade para simular dois aceleradores.
Sete termos são acumulados ao longo do tempo, sem alterar a precisão.
Os acumuladores têm 35 bits, e os resultados são estendidos a 64 bits no C.

O bitstream é o mesmo para Alice e Bob. IP e papel master/slave são configurações
dos programas/Linux e não precisam de bitstreams diferentes.

### 2.1. Diagrama das duas unidades por FPGA

![Duas unidades 7×7 por FPGA](../img/distributed14x14/multiplicador_duplo.svg)

*Figura 1 — Arquitetura funcional de `matrix_dual_mm`, idêntica nas duas placas.
O ARM escreve operandos e START via MMIO em `0x20012000`. O controlador fornece
`busy`, `phase` e `k` às duas unidades, que iniciam na mesma borda. Cada unidade
produz 49 resultados de 35 bits, lidos com extensão de sinal para 64 bits.*

### 2.2. Caminho de dados de uma saída 7×7

![Acumulação de uma saída do bloco 7×7](../img/distributed14x14/celula_mac.svg)

*Figura 2 — Cada unidade instancia 49 células, uma por posição `(i,j)`.
Na fase 0 registra-se o produto signed de 16×16 bits; na fase 1 o produto
estendido é acumulado. Em `k=0`, ele substitui o acumulado anterior.
Para `k=0..6`, são 14 ciclos por produto de blocos. As 98 células das duas
unidades trabalham simultaneamente; os registradores de operandos permitem
selecionar o mesmo índice `k` em todas elas.*

Os diagramas representam o RTL, e não o posicionamento físico do Quartus.
Existem **98 operadores de multiplicação** no RTL por placa; o Fitter reportou
**49 blocos DSP físicos** no projeto completo. São contagens diferentes: a
implementação permite acomodar operadores em um mesmo bloco físico.
Os acumuladores, seletores, registradores e a interface também consomem lógica.
A contagem física válida é a do [relatório Quartus](evidencias/distributed14x14/quartus_resumo.txt).

Os desenhos estão disponíveis em SVG vetorial e PNG para impressão ou slides,
junto com os fontes Graphviz `.dot` e o [script de geração](../img/distributed14x14/gerar.sh).

## 3. Concorrência entre as placas

O protocolo TCP tem uma barreira por rodada:

```text
Alice                         Bob
  | -------- WORK ----------> |  recebe A inferior e B completa
  | prepara a rodada          |  prepara a rodada
  | <------- READY ---------- |  ambas as unidades locais já carregadas
  | -------- GO ------------> |
  | inicia 2 unidades         |  inicia 2 unidades ao receber GO
  | calcula sem esperar Bob   |  calcula
  |         rodada seguinte   |
  | <------- RESULT --------- |  C10/C11 somados
  | reúne C e verifica ARM    |
```

Alice não espera o resultado de Bob para executar sua rodada. Os trabalhos
são concorrentes, mas **TCP e Linux não sincronizam as bordas de clock das
duas FPGAs**. Para operações muito curtas, não se garante sobreposição temporal
dos ciclos de cálculo entre as placas; a simultaneidade exata é garantida
apenas entre as duas unidades de cada FPGA.

`--repeat 100000` prolonga o lote de cada rodada, repetindo os mesmos operandos,
e facilita estudar concorrência em intervalos maiores. Ainda não é uma garantia
de alinhamento entre placas. O padrão é uma operação por bloco (`--repeat 1`).

## 4. Estrutura dos arquivos

- [Programas C](../software/DistributedMatrix14x14/): `alice.c`, `bob.c`, cálculo,
  driver MMIO, protocolo TCP e testes.
- [Circuito FPGA](../fpga/DistributedMatrix14x14/): duas unidades `matrix7_mac`,
  wrapper `matrix_dual_mm`, componente Platform Designer e scripts de build.
- [Relatório do 7×7 anterior](RELATORIO_MATRIX_MULTIPLICATION_7x7.md): contexto
  sobre recursos, programação e interpretação de tempos.

Os comentários são em português. O cálculo é C11; rede, relógio e acesso à
memória física usam interfaces Linux. O driver usa `volatile` e `dmb sy` em
AArch64 para ordenar MMIO. Não há dependência de BLAS.

## 5. Compilar no laptop

O padrão mantém as convenções da demonstração `SoC/gsensor`:
`ARCH=arm64`, `CROSS_COMPILE=aarch64-none-linux-gnu-` e GCC como CC/LD.
Usa `-O3 -g -Wall -Werror -Wextra -Wpedantic -std=c11 -fno-lto` e ligação estática.

Na raiz do repositório, neste laptop:

```bash
make -C software/DistributedMatrix14x14 \
  CROSS_COMPILE=/opt/Xilinx/Vitis/2024.1/gnu/aarch64/lin/aarch64-linux/bin/aarch64-linux-gnu-

file software/DistributedMatrix14x14/build/alice
file software/DistributedMatrix14x14/build/bob
```

Ambos devem ser ELF ARM AArch64, estaticamente ligados. Não use compilador
bare metal nem Nios V. Ao trocar toolchain/opções, use `make clean` primeiro.
Só os executáveis serão copiados às placas; não se compila nelas.

## 6. Testar sem placas

```bash
make -C software/DistributedMatrix14x14 check
make -C fpga/DistributedMatrix14x14 sim
```

Os testes TCP usam sockets reais em loopback; ambientes que bloqueiam sockets
precisam liberar sua criação. Não precisam de root nem acessam `/dev/mem`.

O backend `cpu` permite testar Alice/Bob no laptop ou nas placas sem o circuito
novo. Em dois terminais no laptop:

```bash
# Terminal 1
software/DistributedMatrix14x14/build/native/bob \
  --backend cpu --listen 127.0.0.1 --once

# Terminal 2
software/DistributedMatrix14x14/build/native/alice \
  --backend cpu --bob 127.0.0.1 --seed 12345
```

Este backend é uma **emulação funcional em C**, com unidades calculadas em
sequência na CPU. A saída o identifica e informa zero ciclos FPGA; não fornece
uma medição nem uma simulação de paralelismo físico.

Também é possível validar primeiro o cabo/protocolo **nas placas**, antes de
trocar os bitstreams. Em Bob execute `./bob --backend cpu --listen 192.168.8.3`;
em Alice, `./alice --backend cpu --bob 192.168.8.3 --seed 12345`. Esses comandos
não precisam de root e não acessam a FPGA. Encerre Bob com Ctrl+C antes de
reiniciá-lo no backend FPGA. Os dois nós precisam usar o mesmo backend.

## 7. Compilar o circuito completo

Configure as ferramentas no laptop:

```bash
export PATH=/home/asaa/altera_pro/26.3/quartus/bin:/home/asaa/altera_pro/26.3/quartus/sopc_builder/bin:$PATH

sh fpga/DistributedMatrix14x14/scripts/prepare_ghrd.sh \
  /home/asaa/Desktop/Cognus/DE25-Nano/codex/fpga/MatrixMultiplication7x7/build/ghrd_7x7

sh fpga/DistributedMatrix14x14/scripts/build_ghrd.sh
```

O projeto anterior é copiado e preservado. A nova cópia fica em
`fpga/DistributedMatrix14x14/build/ghrd_dual`. Na cópia, o script remove os
aceleradores antigos e insere `matrix_dual_0`, conectado ao clock/reset dos
periféricos e a `pb_cpu_0.m0`. A janela de 4096 bytes em `0x00012000` cabe
na ponte existente de 17 bits.

Sem argumento, a preparação usa o ResourcePackage original, podendo exigir
os upgrades de IP já documentados. A preparação recusa sobrescrever uma cópia
existente; um segundo argumento permite outro diretório absoluto de saída.
O build atualiza o RTL, gera HDL, compila e incorpora o SPL com `quartus_pfg`.

O projeto completo a abrir no Quartus é:

```text
fpga/DistributedMatrix14x14/build/ghrd_dual/golden_top.qpf
```

O projeto isolado `fpga/DistributedMatrix14x14/quartus/DistributedMatrix14x14.qpf`
serve para estudo/síntese do núcleo, não para programar a placa.

## 8. Carregar nas duas placas

Depois de uma compilação bem-sucedida, carregue o mesmo arquivo em cada FPGA:

```text
fpga/DistributedMatrix14x14/build/ghrd_dual/output_files/golden_top_hps.sof
```

No Programmer, escolha o USB-Blaster correto em Hardware Setup, faça Auto
Detect, selecione a FPGA, associe esse arquivo com Change File, marque
Program/Configure e aguarde 100%. Com dois cabos conectados, identifique o
cabo de cada placa; não suponha que uma seleção programe automaticamente ambas.

Use o arquivo novo da pasta `DistributedMatrix14x14`, não o 7×7 antigo nem
os arquivos em `reference_bitstreams`. A programação pode reiniciar o HPS e
perder IPs temporários. O `.sof` é volátil; não grava a flash QSPI.

Carregue o circuito **antes** de executar com `--backend fpga` (padrão).
Sem uma ponte/circuito operante, o acesso MMIO pode bloquear; o timeout de
polling não cancela uma leitura de barramento bloqueada.

## 9. Rede Alice–Bob

![Rede do experimento distribuído](../img/distributed14x14/rede.svg)

*Figura 3 — Laptop `192.168.8.1/24` pela USB Ethernet de Alice;
Alice `192.168.8.2/24` na ponte `br0`; Bob `192.168.8.3/24` em `eth0`.
O tráfego TCP de cálculo usa o cabo Ethernet direto entre as placas.
Não há sincronização de clock entre FPGAs pelo cabo.*

O [guia completo da rede local](REDE_LOCAL_DUAS_DE25_NANO.md) reúne preparação,
validação e reversão da configuração manual. Os [scripts usados na bancada](../scripts/rede-de25/README.md)
estão versionados: `placa1.sh` para Alice, `placa2.sh` para Bob e `laptop.sh`
para o computador. Execute o script de Alice pela UART, pois a migração de IP
pode interromper SSH. Confira também o ajuste do NetworkManager descrito abaixo.


No console de cada placa, confira:

```bash
ip -br addr show dev eth0
cat /sys/class/net/eth0/carrier
```

Na instalação validada, Alice tem `192.168.8.2/24` em **`br0`**, que reúne
`usb0` (acesso do laptop) e `eth0` (cabo até Bob). Bob tem `192.168.8.3/24`
diretamente em **`eth0`**. O IP de Alice fica na ponte, não na porta membro.
Se necessário e com a ponte já criada, configure:

```bash
# Alice
sudo ip addr add 192.168.8.2/24 dev br0
sudo ip link set br0 up
sudo ip link set eth0 up

# Bob
sudo ip addr add 192.168.8.3/24 dev eth0
sudo ip link set eth0 up
```

Não repita `ip addr add` se o endereço correto já estiver presente. Alice deve
conseguir `ping -c 3 192.168.8.3`; Bob, `ping -c 3 192.168.8.2`. Não é necessário
roteador/gateway para essa sub-rede direta. O programa usa TCP porta **5000**;
se houver firewall, essa conexão precisa ser permitida entre os nós.

No primeiro teste físico ocorreu timeout: o NetworkManager de Alice tentava
DHCP em `eth0`, fora da ponte, e `br0` continha somente `usb0`. O SSH do laptop
até Alice continuava funcionando, mas Alice não alcançava Bob por ARP/ping.
O enlace físico de `eth0` permanecia ativo (`carrier=1`).

Foi aplicado em Alice este ajuste de execução:

```bash
sudo nmcli device set eth0 managed no
sudo ip link set dev eth0 master br0
sudo ip link set dev eth0 up
ip link show master br0
```

Depois disso, `eth0` e `usb0` apareceram como membros de `br0`, o ping chegou
a Bob e o teste distribuído passou. Esse ajuste corresponde à topologia
bridge desta instalação; não é necessário numa ligação direta sem ponte.
Não foi criado um perfil permanente de bridge/porta no NetworkManager.

O laptop precisa de um caminho de acesso próprio para copiar arquivos a cada
placa. Se o cabo Ethernet liga somente Alice a Bob, ele não coloca o laptop
automaticamente nessa rede. Use o acesso SSH/USB já disponível ou conecte o
laptop à mesma rede para as cópias. A comunicação de cálculo continua sendo
exclusivamente Ethernet entre Alice e Bob.

## 10. Copiar e iniciar Bob primeiro

Se o laptop alcança os dois IPs por SSH:

```bash
scp software/DistributedMatrix14x14/build/alice terasic@192.168.8.2:alice
scp software/DistributedMatrix14x14/build/bob terasic@192.168.8.3:bob
```

No terminal de **Bob**:

```bash
sudo ./bob --listen 192.168.8.3
```

Ele inicializa o circuito e aguarda Alice na porta 5000. Continua servindo
conexões sucessivas até Ctrl+C. `--once` encerra após uma única conexão,
útil para testes automatizados.

No terminal de **Alice**:

```bash
sudo ./alice --bob 192.168.8.3
```

Para repetir exatamente os dados de um ensaio:

```bash
sudo ./alice --bob 192.168.8.3 --seed 12345
```

Para prolongar os lotes, mantendo a mesma entrada em todas as repetições:

```bash
sudo ./alice --bob 192.168.8.3 --seed 12345 --repeat 100000
```

Bob recebe a contagem pela rede; não é necessário repassá-la em sua linha
de comando. Ambos aceitam `--port`, `--base` e `--timeout`. Os padrões são
5000, `0x20012000` e 10 segundos para operações de rede. O connect também usa
esse prazo; o accept do servidor aguarda clientes sem prazo.

## 11. Saída e interpretação

Alice deve informar:

```text
SUCESSO: os 196 resultados coincidem com o ARM de Alice.
```

Também informa o backend de cada nó, repetições, ciclos contados e o tempo
total distribuído (incluindo TCP, MMIO e coordenação). A referência ARM é uma
chamada única: seu tempo é informativo, sem o tratamento estatístico do antigo
benchmark 7×7. Não é feita uma afirmação automática de aceleração.

Por rodada, as duas unidades locais operam juntas em 14 ciclos. Duas rodadas
somam 28 ciclos ativos por placa: **280 ns nominais por repetição a 100 MHz**,
se a temporização desse clock for atendida. Isso exclui as somas de parcelas
no ARM, as barreiras de rede, as transferências e o desalinhamento entre nós;
não é o tempo distribuído 14×14 de ponta a ponta.

Em caso de divergência, Alice informa a primeira posição e os dois valores,
retornando código diferente de zero. Falhas TCP, desconexão, prazo excedido,
versão/ID incorretos e erros no acelerador interrompem a tarefa; não há
resultado parcial marcado como correto nem fallback silencioso para CPU.
Cada Bob atende uma conexão por vez. Use um único programa por acelerador.

## 12. Protocolo binário

Cada mensagem tem cabeçalho de 24 bytes, seis inteiros unsigned de 32 bits
em ordem de rede (big-endian): magic `0x4d31344e`, versão 1, tipo, ID da
transação, comprimento do payload e dimensão 14. Não se enviam structs C cruas.

| Tipo | Payload |
| --- | --- |
| WORK | Repetições u32, 98 valores de A inferior e 196 valores de B, signed i16; 592 bytes |
| READY | Rodada u32 e backend u32; 8 bytes |
| GO | Rodada u32; 4 bytes |
| RESULT | Backend u32, clock u32, ciclos u64, tempo local u64 e 98 resultados signed i64; 808 bytes |
| ERROR | Texto de diagnóstico, até 255 bytes |

READY/GO ocorrem duas vezes. Os dados signed são codificados explicitamente,
sem depender de endianess, padding ou conversões signed fora de faixa.
Leituras/escritas tratam mensagens parciais e EINTR; sockets têm prazos de
recepção/envio. O ID e a rodada verificam a sequência da transação. Não há
reconexão automática: execute outra tarefa depois de corrigir uma falha.

## 13. Estado da validação

- C: 104 pares 14×14, incluindo extremos e a decomposição/soma de oito blocos.
- Codificação: toda a faixa signed i16 e casos signed i64, incluindo limites.
- TCP local real: conexões sucessivas, fragmentação, versão inválida, resultado
  incorreto, desconexão e timeout.
- RTL: 104 pares de blocos independentes; ambas as unidades corretas em 14 ciclos,
  contagem de lotes, busy e reset.
- UBSan: testes numéricos/serialização sem erro observado.
- Cross-compiling: `alice` e `bob` como ELF estáticos ARM AArch64.

O teste físico foi executado pelo agente por SSH em **26/12/2026**, depois de
o usuário carregar o circuito nas duas placas e de corrigir a associação de
`eth0` à ponte de Alice. Os hashes dos executáveis nas placas foram conferidos
e coincidiram com os do laptop. A saída real de Alice foi:

```text
SUCESSO: os 196 resultados coincidem com o ARM de Alice.
Alice: FPGA; Bob: FPGA. Duas unidades 7x7 por FPGA, duas rodadas.
Repetições por bloco: 1; ciclos Alice=28, Bob=28.
Total distribuído (TCP, MMIO e coordenação): 26.060 ms; referência ARM, chamada única: 3.050 us.
Aritmética nominal por placa, somando duas rodadas: 280.00 ns/repetição (28 ciclos a 100 MHz; exclui somas ARM e comunicação).
```

Bob confirmou o envio de seus dois blocos finais. Foi usado um par aleatório
de matrizes, sem `--seed`, e uma repetição por bloco. O resultado sustenta a
corretude desse ensaio, não uma campanha extensa de desempenho ou uma prova
de início simultâneo entre as placas. O tempo total inclui TCP/coordenação
e é maior que o cálculo ARM isolado; os 280 ns representam somente ciclos
aritméticos locais. A referência ARM é uma chamada única, sem estatística.

O servidor do teste foi iniciado com `--once` e encerrou após essa tarefa.
Para novos ensaios é necessário iniciar Bob novamente.

O build completo foi concluído com sucesso em 26/12/2026 e confirmou
49/188 DSPs e 15.242/46.800 ALMs (33%). Setup/hold passaram a 100 MHz nos
caminhos analisados. Os avisos de sign-off herdados do GHRD continuam
documentados no [README FPGA](../fpga/DistributedMatrix14x14/README.md).

Evidências locais preservadas no repositório:

- [Resumo do Quartus](evidencias/distributed14x14/quartus_resumo.txt).
- [Saída dos testes C/TCP](evidencias/distributed14x14/testes_locais.txt).
- [Saída real de Alice](evidencias/distributed14x14/saida_alice_placa.txt).
- [Confirmação real de Bob](evidencias/distributed14x14/saida_bob_placa.txt).
- [Estado da validação e hashes locais](evidencias/distributed14x14/validacao.json).

Executáveis, bitstreams e caches de compilação permanecem em `build/`, fora
do histórico Git. Os hashes de Alice/Bob foram verificados por SSH; o hash
do SOF identifica o arquivo local, pois o bitstream não foi extraído das FPGAs.
