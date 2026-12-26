# DistributedMatrix14x14 — duas unidades 7×7 por FPGA

O mesmo circuito é usado em Alice e Bob. Veja o
[guia completo do projeto](../../docs/GUIA_DISTRIBUTED_MATRIX_14x14.md).

`matrix7_mac.v` tem 49 multiplicadores signed 16×16 e 49 acumuladores de 35
bits. Dois ciclos por termo k, sete termos, totalizam 14 ciclos. O wrapper
`matrix_dual_mm.v` instancia **duas unidades** com o mesmo controlador de
phase/k e o mesmo START. Não são duas cópias do antigo núcleo de 147 DSPs.

## Compilar

O projeto isolado é `quartus/DistributedMatrix14x14.qpf`. Para gerar um circuito
programável na placa, prepare e compile uma cópia completa do GHRD:

```bash
export PATH=/home/asaa/altera_pro/26.3/quartus/bin:/home/asaa/altera_pro/26.3/quartus/sopc_builder/bin:$PATH
sh fpga/DistributedMatrix14x14/scripts/prepare_ghrd.sh \
  /home/asaa/Desktop/Cognus/DE25-Nano/codex/fpga/MatrixMultiplication7x7/build/ghrd_7x7
sh fpga/DistributedMatrix14x14/scripts/build_ghrd.sh
```

Use o `build/ghrd_dual/golden_top.qpf` deste diretório no Quartus. O arquivo
de carga é `build/ghrd_dual/output_files/golden_top_hps.sof`.
O guia explica a carga em cada USB-Blaster e a configuração Ethernet.

## Registradores

Base relativa ao lightweight: `0x00012000`; física HPS: **`0x20012000`**.
Janela de 4096 bytes, endereços Avalon de 10 bits em palavras de 32 bits.
O banco da unidade 1 começa em `0x800`; os registradores globais existem
somente no início da janela, sem espelhamento no banco 1.

| Offset em bytes | Registrador |
| --- | --- |
| `0x00` | CONTROL: escrever 1 inicia ambas; 0 limpa DONE quando idle |
| `0x04` | STATUS: bit 0 DONE, bit 1 busy |
| `0x08` | ID: `0x4d4d0e02` |
| `0x0c` | CYCLES: 14 × RUNS por rodada |
| `0x10` | RUNS: 1 a 1.000.000; padrão 1 |
| `0x18` | Clock configurado: 100.000.000 Hz |
| `0x1c` | Latência: 14 ciclos |
| `0x20` | Número de unidades: 2 |
| `0x100..0x1c0` | A da unidade 0: 49 palavras, low 16 bits signed |
| `0x200..0x2c0` | B da unidade 0 |
| `0x400..0x584` | C da unidade 0: 49 pares low/high, extensão signed a 64 bits |
| `0x900..0x9c0` | A da unidade 1 |
| `0xa00..0xac0` | B da unidade 1 |
| `0xc00..0xd84` | C da unidade 1 |

Escritas são ignoradas enquanto busy. O primeiro termo substitui o acumulador
da operação anterior; os demais são somados. Os resultados ficam estáveis
após DONE até uma nova execução/reset. Cada nó executa duas rodadas, somando
os blocos em seu ARM em 64 bits.

## Testes

```bash
make -C fpga/DistributedMatrix14x14 sim
```

O testbench verifica 104 pares de blocos independentes, saídas das duas
unidades em 14 ciclos, negativos/extremos, múltiplas repetições, proteção
durante busy e reset no meio do cálculo.

A síntese isolada no Quartus Pro 26.3 estimou 49 DSPs após merging e 6.558
ALMs, com 98 multiplicadores inferidos. O Fitter confirmou o empacotamento dos
98 multiplicadores em **49 blocos DSP** no sistema completo.

## Resultado da compilação completa em 26/12/2026

| Item | Resultado |
| --- | --- |
| Quartus | Pro 26.3.0 Build 114 |
| Compilação completa | Successful |
| DSPs físicos | 49 / 188 (26%) |
| ALMs, incluindo GHRD | 15.242 / 46.800 (33%) |
| Registradores | 24.183 |
| Memória em blocos | 2.098.688 / 7.331.840 bits (29%) |
| Clock efetivo configurado para cálculo | 100 MHz |
| Setup do domínio de cálculo | Pass, slack +3,069 ns |
| Hold do domínio de cálculo | Pass, slack mínimo 0,000 ns |
| Fmax reportada do domínio | 144,28 MHz; mantido o clock de 100 MHz |
| SOF com SPL | Gerado com sucesso às 15:22:02 |

O tempo nominal é 140 ns por rodada, com duas unidades ativas simultaneamente;
as duas rodadas somam 280 ns de ciclos aritméticos locais, sem somas ARM ou
comunicação. Não é uma medição física do tempo completo distribuído.

Assim como no projeto base, o painel global Design Closure marca Fail por
avisos herdados, embora Timing Closure, setup e hold dos caminhos analisados
passem. Permanecem `RES-50001` (reset assíncrono) e `TMC-20012` (restrição de
saída ausente), com saídas LED sem restrição. Não foram suprimidos esses avisos.

O usuário programou as duas FPGAs. Em 26/12/2026, o teste executado por SSH
confirmou todos os 196 resultados iguais ao ARM, com backend FPGA em Alice
e Bob e 28 ciclos ativos em cada placa. A saída, os tempos e o ajuste da
ponte Ethernet de Alice estão no guia do projeto. O tempo total distribuído
observado foi 26,060 ms; a referência ARM, em chamada única, levou 3,050 µs.
