#include "project.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

void multiply7(const int16_t a[49], const int16_t b[49], int64_t c[49])
{
    unsigned i,j,k;
    for (i=0;i<7;++i) for(j=0;j<7;++j) {
        int64_t sum=0;
        for(k=0;k<7;++k) sum+=(int64_t)a[7*i+k]*b[7*k+j];
        c[7*i+j]=sum;
    }
}
void multiply14(const int16_t a[196], const int16_t b[196], int64_t c[196])
{
    unsigned i,j,k;
    for(i=0;i<14;++i) for(j=0;j<14;++j) {
        int64_t sum=0;
        for(k=0;k<14;++k) sum+=(int64_t)a[14*i+k]*b[14*k+j];
        c[14*i+j]=sum;
    }
}
int random_inputs(int16_t a[196], int16_t b[196], const Options *o)
{
    unsigned i;
    uint16_t raw[392];
    if(o->has_seed) {
        // Gerador determinístico para repetir um teste; não é criptográfico.
        uint32_t state=o->seed;
        for(i=0;i<392;++i) {
            state=state*UINT32_C(1664525)+UINT32_C(1013904223);
            raw[i]=(uint16_t)(state>>16);
        }
    } else {
        FILE *f=fopen("/dev/urandom","rb");
        size_t count;
        if(!f) return -1;
        count=fread(raw,sizeof raw[0],392,f);
        fclose(f);
        if(count!=392) { errno=EIO; return -1; }
    }
    for(i=0;i<196;++i) {
        a[i]=(int16_t)((int32_t)raw[i]-32768);
        b[i]=(int16_t)((int32_t)raw[196+i]-32768);
    }
    return 0;
}
void node_init_data(Node *n, const int16_t rows[98], const int16_t b[196])
{
    memcpy(n->rows,rows,sizeof n->rows);
    memcpy(n->b,b,sizeof n->b);
    memset(n->result,0,sizeof n->result);
    n->cycles=n->elapsed_ns=0;
}
int node_prepare(Node *n, unsigned round)
{
    unsigned unit,i,j;
    int16_t a[49],b[49];
    if(round>1) { errno=EINVAL; return -1; }
    // As linhas locais são as sete superiores (Alice) ou inferiores (Bob).
    // Rodada 0 usa k=0..6; rodada 1 usa k=7..13.
    for(unit=0;unit<2;++unit) {
        for(i=0;i<7;++i) for(j=0;j<7;++j) {
            a[7*i+j]=n->rows[14*i+7*round+j];
            b[7*i+j]=n->b[(7*round+i)*14+7*unit+j];
        }
        if(accel_load(&n->accel,unit,a,b)<0) return -1;
    }
    return 0;
}
int node_execute(Node *n)
{
    int64_t blocks[2][49];
    uint32_t cycles;
    unsigned unit,i,j;
    uint64_t start=now_ns();
    if(accel_run(&n->accel,blocks,&cycles)<0) return -1;
    n->elapsed_ns+=now_ns()-start;
    n->cycles+=cycles;
    // Soma das duas parcelas de cada Cij feita no ARM local, em 64 bits.
    for(unit=0;unit<2;++unit) for(i=0;i<7;++i) for(j=0;j<7;++j)
        n->result[14*i+7*unit+j]+=blocks[unit][7*i+j];
    return 0;
}
