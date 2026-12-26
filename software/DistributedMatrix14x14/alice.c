#include "project.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(int argc,char **argv)
{
    Options o;
    Node node;
    Stats bob;
    int16_t a[196],b[196];
    int64_t reference[196],distributed[196];
    unsigned char work[WORK_BYTES],result[RESULT_BYTES],message[8];
    uint32_t job=(uint32_t)getpid(),remote_backend=0;
    unsigned round,i;
    uint64_t start,arm_ns,total_ns;
    int fd=-1,rc=EXIT_FAILURE,opened=0;
    if(options_parse(argc,argv,&o,0)<0) return EXIT_FAILURE;
    if(random_inputs(a,b,&o)<0) { perror("Alice: entradas");return EXIT_FAILURE; }
    start=now_ns();multiply14(a,b,reference);arm_ns=now_ns()-start;
    if(accel_open(&node.accel,&o)<0) { perror("Alice: circuito dual/ID/base");return EXIT_FAILURE; }
    opened=1;
    node_init_data(&node,a,b);
    encode_work(work,a+98,b,o.repeats);
    start=now_ns();
    fd=net_connect(&o);
    if(fd<0||net_send(fd,MSG_WORK,job,work,WORK_BYTES)<0) goto fail;
    for(round=0;round<2;++round) {
        // READY significa que os dois nós já carregaram a rodada. GO libera
        // Bob, e Alice inicia sem esperar seu resultado: trabalhos concorrentes.
        if(node_prepare(&node,round)<0||net_expect(fd,MSG_READY,job,8)<0||net_read(fd,message,8)<0) goto fail;
        if(get32(message)!=round) { errno=EPROTO;goto fail; }
        if(round==0) remote_backend=get32(message+4);
        if(get32(message+4)!=remote_backend||
           (remote_backend!=FPGA_BACKEND&&remote_backend!=CPU_BACKEND)) { errno=EPROTO;goto fail; }
        if(remote_backend!=(uint32_t)o.backend) {
            fprintf(stderr,"Alice e Bob devem usar o mesmo backend (fpga ou cpu).\n");
            errno=EPROTO;goto fail;
        }
        put32(message,round);
        if(net_send(fd,MSG_GO,job,message,4)<0||node_execute(&node)<0) goto fail;
    }
    if(net_expect(fd,MSG_RESULT,job,RESULT_BYTES)<0||net_read(fd,result,RESULT_BYTES)<0) goto fail;
    memcpy(distributed,node.result,sizeof node.result);
    if(decode_result(result,distributed+98,&bob)<0) goto fail;
    if(bob.backend!=remote_backend ||
       bob.cycles!=(bob.backend==FPGA_BACKEND?UINT64_C(28)*o.repeats:0)) { errno=EPROTO;goto fail; }
    total_ns=now_ns()-start;
    for(i=0;i<196;++i) if(distributed[i]!=reference[i]) {
        fprintf(stderr,"FALHA em C[%u,%u]: distribuído=%" PRId64 ", ARM=%" PRId64 "\n",i/14,i%14,distributed[i],reference[i]);
        goto cleanup;
    }
    puts("SUCESSO: os 196 resultados coincidem com o ARM de Alice.");
    printf("Alice: %s; Bob: %s. Duas unidades 7x7 por FPGA, duas rodadas.\n",
        o.backend==FPGA_BACKEND?"FPGA":"CPU (emulação)",bob.backend==FPGA_BACKEND?"FPGA":"CPU (emulação)");
    printf("Repetições por bloco: %" PRIu32 "; ciclos Alice=%" PRIu64 ", Bob=%" PRIu64 ".\n",o.repeats,node.cycles,bob.cycles);
    printf("Total distribuído (TCP, MMIO e coordenação): %.3f ms; referência ARM, chamada única: %.3f us.\n",
        total_ns/1e6,arm_ns/1e3);
    if(o.backend==FPGA_BACKEND&&bob.backend==FPGA_BACKEND)
        printf("Aritmética nominal por placa, somando duas rodadas: %.2f ns/repetição (28 ciclos a 100 MHz; exclui somas ARM e comunicação).\n",
            1e9*(double)node.cycles/100000000/o.repeats);
    rc=EXIT_SUCCESS;goto cleanup;
fail:
    perror("Alice: execução distribuída");
cleanup:
    if(fd>=0) close(fd);
    if(opened) accel_close(&node.accel);
    return rc;
}
