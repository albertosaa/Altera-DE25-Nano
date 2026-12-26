#include "project.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if(!(x)) { fprintf(stderr,"Teste falhou na linha %d: %s\n",__LINE__,#x);return 1; } } while(0)
int main(void)
{
    Options o={.backend=CPU_BACKEND,.repeats=1,.has_seed=1};
    Node alice,bob;
    int16_t a[196],b[196],rows[98],copy_b[196];
    int64_t ref[196],decoded[98];
    unsigned char work[WORK_BYTES],response[RESULT_BYTES],p[8];
    uint32_t repeats;
    Stats stats;
    unsigned test,i,round;
    int64_t numbers[]={INT64_MIN,INT64_MAX,-INT64_C(7515963392),INT64_C(7516192768),-1,0,1};
    for(i=0;i<sizeof numbers/sizeof numbers[0];++i) { put_i64(p,numbers[i]);CHECK(get_i64(p)==numbers[i]); }
    for(i=0;i<65536;++i) {
        int16_t v=(int16_t)((int32_t)i-32768);
        put_i16(p,v);CHECK(get_i16(p)==v);
    }
    CHECK(accel_open(&alice.accel,&o)==0);CHECK(accel_open(&bob.accel,&o)==0);
    for(test=0;test<104;++test) {
        o.seed=test;
        CHECK(random_inputs(a,b,&o)==0);
        for(i=0;i<196;++i) {
            if(test==0) a[i]=b[i]=0;
            if(test==1) a[i]=b[i]=-32768;
            if(test==2) { a[i]=-32768;b[i]=32767; }
            if(test==3) a[i]=b[i]=(i/14==i%14);
        }
        multiply14(a,b,ref);
        encode_work(work,a+98,b,1);
        CHECK(decode_work(work,rows,copy_b,&repeats)==0&&repeats==1);
        CHECK(!memcmp(rows,a+98,sizeof rows)&&!memcmp(copy_b,b,sizeof b));
        node_init_data(&alice,a,b);node_init_data(&bob,rows,copy_b);
        for(round=0;round<2;++round) {
            CHECK(node_prepare(&alice,round)==0&&node_prepare(&bob,round)==0);
            CHECK(node_execute(&alice)==0&&node_execute(&bob)==0);
        }
        encode_result(response,&bob);
        CHECK(decode_result(response,decoded,&stats)==0);
        CHECK(stats.backend==CPU_BACKEND&&stats.cycles==0&&stats.clock_hz==0);
        for(i=0;i<196;++i) {
            CHECK(ref[i]==(i<98?alice.result[i]:decoded[i-98]));
            if(test==1) CHECK(ref[i]==INT64_C(15032385536));
            if(test==3) CHECK(ref[i]==(i/14==i%14));
        }
    }
    put32(work,0);CHECK(decode_work(work,rows,copy_b,&repeats)<0);
    accel_close(&alice.accel);accel_close(&bob.accel);
    puts("C: 104 pares 14x14, partição em oito produtos, soma e serialização signed corretos.");
    return 0;
}
