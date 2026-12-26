#include "project.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

static int serve(int fd,Node *n)
{
    Header h={0};
    unsigned char work[WORK_BYTES],result[RESULT_BYTES],message[8];
    int16_t rows[98],b[196];
    uint32_t repeats;
    unsigned round;
    if(net_header(fd,&h)<0) goto fail;
    if(h.type!=MSG_WORK||h.bytes!=WORK_BYTES) { errno=EPROTO;goto fail; }
    if(net_read(fd,work,WORK_BYTES)<0||decode_work(work,rows,b,&repeats)<0) goto fail;
    n->accel.repeats=repeats;
    node_init_data(n,rows,b);
    for(round=0;round<2;++round) {
        if(node_prepare(n,round)<0) goto fail;
        put32(message,round);put32(message+4,(uint32_t)n->accel.backend);
        if(net_send(fd,MSG_READY,h.id,message,8)<0||net_expect(fd,MSG_GO,h.id,4)<0||net_read(fd,message,4)<0) goto fail;
        if(get32(message)!=round) { errno=EPROTO;goto fail; }
        if(node_execute(n)<0) goto fail;
    }
    encode_result(result,n);
    if(net_send(fd,MSG_RESULT,h.id,result,RESULT_BYTES)<0) goto fail;
    puts("Bob: dois blocos finais enviados a Alice.");fflush(stdout);
    return 0;
fail:
    perror("Bob: tarefa interrompida");
    net_error(fd,h.id,"Falha de protocolo, comunicação ou cálculo no nó Bob.");
    return -1;
}
int main(int argc,char **argv)
{
    Options o;
    Node node;
    int listener,fd,rc=EXIT_SUCCESS;
    if(options_parse(argc,argv,&o,1)<0) return EXIT_FAILURE;
    if(accel_open(&node.accel,&o)<0) { perror("Bob: circuito dual/ID/base");return EXIT_FAILURE; }
    listener=net_listen(&o);
    if(listener<0) { perror("Bob: listen");accel_close(&node.accel);return EXIT_FAILURE; }
    printf("Bob aguardando Alice em %s:%u (%s).\n",o.address,(unsigned)o.port,
        o.backend==FPGA_BACKEND?"FPGA":"CPU: emulação funcional");fflush(stdout);
    do {
        do { fd=accept(listener,NULL,NULL); } while(fd<0&&errno==EINTR);
        if(fd<0) { perror("Bob: accept");rc=EXIT_FAILURE;break; }
        if(net_configure(fd,o.timeout)<0||serve(fd,&node)<0) rc=EXIT_FAILURE;
        close(fd);
        // O servidor reaproveita o circuito e aceita outra conexão. Uma tarefa
        // falha não resulta em um resultado parcial marcado como correto.
    } while(!o.once);
    close(listener);accel_close(&node.accel);
    return rc;
}
