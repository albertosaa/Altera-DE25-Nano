# DistributedMatrix14x14 — executáveis Alice e Bob

Programas C para duas DE25-Nano, com duas unidades FPGA 7×7 por placa e TCP
Ethernet entre Alice (`192.168.8.2`) e Bob (`192.168.8.3`).

**Teste físico concluído em 26/12/2026:** os 196 resultados coincidiram com
o ARM de Alice, com ambos os backends em FPGA e 28 ciclos por placa.

Consulte o [guia completo](../../docs/GUIA_DISTRIBUTED_MATRIX_14x14.md) para
particionamento, protocolo, testes, programação das duas FPGAs e interpretação
dos tempos. O novo circuito é obrigatório para o backend FPGA.

## Compilação no laptop

```bash
make -C software/DistributedMatrix14x14 \
  CROSS_COMPILE=/opt/Xilinx/Vitis/2024.1/gnu/aarch64/lin/aarch64-linux/bin/aarch64-linux-gnu-
```

Na raiz do repositório, o comando produz `build/alice` e `build/bob` neste
diretório, ambos estáticos AArch64. O prefixo padrão é o das demonstrações,
`aarch64-none-linux-gnu-`; adapte o caminho da toolchain em outro laptop.

## Execução nas placas

Após carregar o mesmo **novo** `golden_top_hps.sof` nas duas placas e copiar
os executáveis:

```bash
# Bob primeiro
sudo ./bob --listen 192.168.8.3

# Alice, em outro terminal/placa
sudo ./alice --bob 192.168.8.3
```

Padrões: TCP 5000, base física `0x20012000`, uma repetição por bloco. Alice
gera novas A/B signed de 16 bits por execução e verifica todos os 196 resultados
contra o cálculo 14×14 completo em seu ARM. Bob não gera matrizes diferentes.

## Arquivos

| Arquivo | Função |
| --- | --- |
| `alice.c` | Master, barreiras por rodada, montagem e comparação |
| `bob.c` | Servidor de tarefas e envio da metade inferior de C |
| `matrix.c` | Referência 14×14, cálculo 7×7 e extração/soma de blocos |
| `accelerator.c` | MMIO das duas unidades e backend CPU para testes |
| `net.c` | TCP, mensagens completas e serialização portátil |
| `options.c` | Configuração e relógio monotônico |
| `project.h` | Tipos, constantes e interfaces comuns |
| `tests/` | Testes numéricos, de protocolo e de integração |

## Testes locais

```bash
make -C software/DistributedMatrix14x14 check
```

O backend CPU não acessa `/dev/mem` nem fornece tempos FPGA. Para uso manual,
inicie `build/native/bob --backend cpu --listen 127.0.0.1` e, em outro terminal,
`build/native/alice --backend cpu --bob 127.0.0.1 --seed 12345`.
