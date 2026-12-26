#define _POSIX_C_SOURCE 200809L
#include "project.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

uint64_t now_ns(void)
{
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t)<0) { perror("clock_gettime"); exit(EXIT_FAILURE); }
    return (uint64_t)t.tv_sec*UINT64_C(1000000000)+(uint64_t)t.tv_nsec;
}
static int number(const char *s, uint64_t max, uint64_t *value)
{
    char *end;
    unsigned long long n;
    errno=0; n=strtoull(s,&end,0);
    if(errno || s[0]=='-' || end==s || *end || n>max) return -1;
    *value=n; return 0;
}
int options_parse(int argc, char **argv, Options *o, int bob)
{
    int i;
    *o=(Options){.address="192.168.8.3",.port=5000,
        .base=DEFAULT_BASE,.repeats=1,.backend=FPGA_BACKEND,.timeout=10};
    for(i=1;i<argc;++i) {
        const char *key=argv[i];
        uint64_t n;
        if(!strcmp(key,"--once") && bob) { o->once=1; continue; }
        if(!strcmp(key,"--help")) goto usage;
        if(i+1>=argc) goto bad;
        ++i;
        if((!strcmp(key,"--listen") && bob)||(!strcmp(key,"--bob") && !bob))
            o->address=argv[i];
        else if(!strcmp(key,"--backend")) {
            if(!strcmp(argv[i],"fpga")) o->backend=FPGA_BACKEND;
            else if(!strcmp(argv[i],"cpu")) o->backend=CPU_BACKEND;
            else goto bad;
        } else if(!strcmp(key,"--port")) {
            if(number(argv[i],65535,&n)<0||n==0) goto bad;
            o->port=(uint16_t)n;
        } else if(!strcmp(key,"--base")) {
            if(number(argv[i],INT64_MAX-4096,&n)<0||n%4096) goto bad;
            o->base=n;
        } else if(!strcmp(key,"--timeout")) {
            if(number(argv[i],120,&n)<0||n==0) goto bad;
            o->timeout=(int)n;
        } else if(!strcmp(key,"--repeat") && !bob) {
            if(number(argv[i],MAX_REPEATS,&n)<0||n==0) goto bad;
            o->repeats=(uint32_t)n;
        } else if(!strcmp(key,"--seed") && !bob) {
            if(number(argv[i],UINT32_MAX,&n)<0) goto bad;
            o->seed=(uint32_t)n; o->has_seed=1;
        } else goto bad;
    }
    return 0;
bad:
    fprintf(stderr,"Opção inválida ou valor fora da faixa.\n");
usage:
    fprintf(stderr,"Uso: %s %s [--port 5000] [--backend fpga|cpu] [--base 0x20012000] [--timeout 10] %s\n",
        argv[0],bob?"[--listen 192.168.8.3]":"[--bob 192.168.8.3]",
        bob?"[--once]":"[--seed NUMERO] [--repeat 1..1000000]");
    return -1;
}
