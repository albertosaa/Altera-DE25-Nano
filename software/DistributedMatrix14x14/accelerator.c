#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#include "project.h"
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

enum { CONTROL=0,STATUS=4,ID=8,CYCLES=12,RUNS=16,CLOCK_HZ=24,LATENCY=28,ENGINES=32,
       BANK=0x800,A=0x100,B=0x200,C=0x400,SPAN=0x1000 };
static void barrier(void)
{
#if defined(__aarch64__)
    __asm__ volatile("dmb sy" ::: "memory");
#endif
}
static uint32_t rd(Accelerator *a,unsigned offset)
{
    uint32_t v;
    barrier(); v=a->regs[offset/4]; barrier(); return v;
}
static void wr(Accelerator *a,unsigned offset,uint32_t v)
{
    barrier(); a->regs[offset/4]=v; barrier();
}
int accel_open(Accelerator *a,const Options *o)
{
    long page;
    uint64_t aligned;
    size_t delta;
    memset(a,0,sizeof *a); a->fd=-1; a->mapping=MAP_FAILED;
    a->backend=o->backend; a->repeats=o->repeats;
    if(a->backend==CPU_BACKEND) return 0;
    page=sysconf(_SC_PAGESIZE);
    if(page<=0) { errno=EINVAL; return -1; }
    aligned=o->base/(uint64_t)page*(uint64_t)page;
    delta=(size_t)(o->base-aligned); a->map_size=delta+SPAN;
    a->fd=open("/dev/mem",O_RDWR|O_SYNC);
    if(a->fd<0) return -1;
    a->mapping=mmap(NULL,a->map_size,PROT_READ|PROT_WRITE,MAP_SHARED,a->fd,(off_t)aligned);
    if(a->mapping==MAP_FAILED) { int e=errno; accel_close(a); errno=e; return -1; }
    a->regs=(volatile uint32_t *)((unsigned char *)a->mapping+delta);
    if(rd(a,ID)!=FPGA_ID||rd(a,CLOCK_HZ)!=100000000||rd(a,LATENCY)!=14||rd(a,ENGINES)!=2) {
        accel_close(a); errno=ENODEV; return -1;
    }
    if(rd(a,STATUS)&2) { accel_close(a); errno=EBUSY; return -1; }
    return 0;
}
void accel_close(Accelerator *a)
{
    if(a->mapping!=MAP_FAILED) munmap(a->mapping,a->map_size);
    if(a->fd>=0) close(a->fd);
    a->mapping=MAP_FAILED; a->fd=-1;
}
int accel_load(Accelerator *a,unsigned unit,const int16_t x[49],const int16_t y[49])
{
    unsigned i;
    if(unit>1) { errno=EINVAL; return -1; }
    if(a->backend==CPU_BACKEND) {
        memcpy(a->a[unit],x,sizeof a->a[unit]); memcpy(a->b[unit],y,sizeof a->b[unit]);
        return 0;
    }
    if(rd(a,STATUS)&2) { errno=EBUSY; return -1; }
    for(i=0;i<49;++i) { wr(a,BANK*unit+A+4*i,(uint16_t)x[i]); wr(a,BANK*unit+B+4*i,(uint16_t)y[i]); }
    return 0;
}
int accel_run(Accelerator *a,int64_t result[2][49],uint32_t *cycles)
{
    unsigned unit,i;
    uint64_t start;
    *cycles=0;
    if(a->backend==CPU_BACKEND) {
        uint32_t n;
        // Emulação FUNCIONAL no ARM/laptop; não simula paralelismo físico.
        for(n=0;n<a->repeats;++n) for(unit=0;unit<2;++unit)
            multiply7(a->a[unit],a->b[unit],result[unit]);
        return 0;
    }
    if(rd(a,STATUS)&2) { errno=EBUSY; return -1; }
    wr(a,CONTROL,0); wr(a,RUNS,a->repeats); wr(a,CONTROL,1);
    start=now_ns();
    while(!(rd(a,STATUS)&1)) if(now_ns()-start>UINT64_C(2000000000)) { errno=ETIMEDOUT; return -1; }
    *cycles=rd(a,CYCLES);
    if(*cycles!=14*a->repeats) { errno=EPROTO; return -1; }
    for(unit=0;unit<2;++unit) for(i=0;i<49;++i) {
        uint32_t low=rd(a,BANK*unit+C+8*i),high=rd(a,BANK*unit+C+8*i+4);
        int64_t hi=high<=INT32_MAX?(int64_t)high:(int64_t)high-INT64_C(4294967296);
        int64_t value=hi*INT64_C(4294967296)+low;
        if(value < -INT64_C(7515963392)||value>INT64_C(7516192768)) { errno=ERANGE; return -1; }
        result[unit][i]=value;
    }
    return 0;
}
