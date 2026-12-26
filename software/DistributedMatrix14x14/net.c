#define _POSIX_C_SOURCE 200809L
#include "project.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#define MAGIC UINT32_C(0x4d31344e)
void put32(unsigned char *p,uint32_t x)
{ p[0]=(unsigned char)(x>>24);p[1]=(unsigned char)(x>>16);p[2]=(unsigned char)(x>>8);p[3]=(unsigned char)x; }
uint32_t get32(const unsigned char *p)
{ return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3]; }
void put64(unsigned char *p,uint64_t x) { put32(p,(uint32_t)(x>>32));put32(p+4,(uint32_t)x); }
uint64_t get64(const unsigned char *p) { return (uint64_t)get32(p)<<32|get32(p+4); }
void put_i16(unsigned char *p,int16_t x)
{ uint16_t u=(uint16_t)x;p[0]=(unsigned char)(u>>8);p[1]=(unsigned char)u; }
int16_t get_i16(const unsigned char *p)
{
    uint32_t u=(uint32_t)p[0]<<8|p[1];
    return (int16_t)(u<=INT16_MAX?(int32_t)u:(int32_t)u-65536);
}
void put_i64(unsigned char *p,int64_t x) { put64(p,(uint64_t)x); }
int64_t get_i64(const unsigned char *p)
{
    uint64_t u=get64(p);
    return u<=INT64_MAX?(int64_t)u:-1-(int64_t)(UINT64_MAX-u);
}
int net_read(int fd,void *data,size_t bytes)
{
    unsigned char *p=data;
    // TCP é um fluxo: recv pode entregar somente parte de uma mensagem.
    while(bytes) {
        ssize_t n=recv(fd,p,bytes,0);
        if(n<0) {
            if(errno==EINTR) continue;
            if(errno==EAGAIN||errno==EWOULDBLOCK) errno=ETIMEDOUT;
            return -1;
        }
        if(n==0) { errno=ECONNRESET;return -1; }
        p+=n;bytes-=(size_t)n;
    }
    return 0;
}
static int send_all(int fd,const void *data,size_t bytes)
{
    const unsigned char *p=data;
    while(bytes) {
        ssize_t n=send(fd,p,bytes,MSG_NOSIGNAL);
        if(n<0) {
            if(errno==EINTR) continue;
            if(errno==EAGAIN||errno==EWOULDBLOCK) errno=ETIMEDOUT;
            return -1;
        }
        if(n==0) { errno=EPIPE;return -1; }
        p+=n;bytes-=(size_t)n;
    }
    return 0;
}
int net_send(int fd,uint32_t type,uint32_t id,const void *payload,uint32_t bytes)
{
    unsigned char h[24];
    put32(h,MAGIC);put32(h+4,1);put32(h+8,type);put32(h+12,id);put32(h+16,bytes);put32(h+20,14);
    if(bytes>4096) { errno=EMSGSIZE;return -1; }
    if(send_all(fd,h,sizeof h)<0) return -1;
    return bytes?send_all(fd,payload,bytes):0;
}
int net_header(int fd,Header *h)
{
    unsigned char p[24];
    if(net_read(fd,p,sizeof p)<0) return -1;
    h->id=get32(p+12);h->type=get32(p+8);h->bytes=get32(p+16);
    if(get32(p)!=MAGIC||get32(p+4)!=1||get32(p+20)!=14||h->bytes>4096) {
        errno=EPROTO;return -1;
    }
    return 0;
}
int net_expect(int fd,uint32_t type,uint32_t id,uint32_t bytes)
{
    Header h;
    if(net_header(fd,&h)<0) return -1;
    if(h.type==MSG_ERROR && h.bytes<256) {
        char message[256];
        if(net_read(fd,message,h.bytes)<0) return -1;
        message[h.bytes]=0;fprintf(stderr,"Erro do outro nó: %s\n",message);
        errno=EPROTO;return -1;
    }
    if(h.type!=type||h.id!=id||h.bytes!=bytes) { errno=EPROTO;return -1; }
    return 0;
}
void net_error(int fd,uint32_t id,const char *message)
{
    size_t n=strlen(message);
    if(n>255) n=255;
    (void)net_send(fd,MSG_ERROR,id,message,(uint32_t)n);
}
int net_configure(int fd,int timeout)
{
    struct timeval t={.tv_sec=timeout,.tv_usec=0};
    int one=1;
    return setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&t,sizeof t)<0 ||
        setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&t,sizeof t)<0 ||
        setsockopt(fd,IPPROTO_TCP,TCP_NODELAY,&one,sizeof one)<0 ? -1:0;
}
int net_connect(const Options *o)
{
    struct sockaddr_in addr={.sin_family=AF_INET,.sin_port=htons(o->port)};
    struct pollfd p;
    int fd,flags,error=0,rc;
    socklen_t len=sizeof error;
    if(inet_pton(AF_INET,o->address,&addr.sin_addr)!=1) { errno=EINVAL;return -1; }
    fd=socket(AF_INET,SOCK_STREAM,0);
    if(fd<0) return -1;
    flags=fcntl(fd,F_GETFL,0);
    if(flags<0||fcntl(fd,F_SETFL,flags|O_NONBLOCK)<0) goto fail;
    rc=connect(fd,(struct sockaddr *)&addr,sizeof addr);
    if(rc<0 && errno!=EINPROGRESS) goto fail;
    if(rc<0) {
        p=(struct pollfd){.fd=fd,.events=POLLOUT};
        do { rc=poll(&p,1,o->timeout*1000); } while(rc<0&&errno==EINTR);
        if(rc==0) { errno=ETIMEDOUT;goto fail; }
        if(rc<0||getsockopt(fd,SOL_SOCKET,SO_ERROR,&error,&len)<0) goto fail;
        if(error) { errno=error;goto fail; }
    }
    if(fcntl(fd,F_SETFL,flags)<0||net_configure(fd,o->timeout)<0) goto fail;
    return fd;
fail:
    error=errno;close(fd);errno=error;return -1;
}
int net_listen(const Options *o)
{
    struct sockaddr_in addr={.sin_family=AF_INET,.sin_port=htons(o->port)};
    int fd,one=1,e;
    if(inet_pton(AF_INET,o->address,&addr.sin_addr)!=1) { errno=EINVAL;return -1; }
    fd=socket(AF_INET,SOCK_STREAM,0);
    if(fd<0) return -1;
    if(setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&one,sizeof one)<0||
       bind(fd,(struct sockaddr *)&addr,sizeof addr)<0||listen(fd,4)<0) {
        e=errno;close(fd);errno=e;return -1;
    }
    return fd;
}
void encode_work(unsigned char p[WORK_BYTES],const int16_t rows[98],const int16_t b[196],uint32_t repeats)
{
    unsigned i;put32(p,repeats);
    for(i=0;i<98;++i) put_i16(p+4+2*i,rows[i]);
    for(i=0;i<196;++i) put_i16(p+200+2*i,b[i]);
}
int decode_work(const unsigned char p[WORK_BYTES],int16_t rows[98],int16_t b[196],uint32_t *repeats)
{
    unsigned i;*repeats=get32(p);
    if(*repeats<1||*repeats>MAX_REPEATS) { errno=EPROTO;return -1; }
    for(i=0;i<98;++i) rows[i]=get_i16(p+4+2*i);
    for(i=0;i<196;++i) b[i]=get_i16(p+200+2*i);
    return 0;
}
void encode_result(unsigned char p[RESULT_BYTES],const Node *n)
{
    unsigned i;
    put32(p,(uint32_t)n->accel.backend);
    put32(p+4,n->accel.backend==FPGA_BACKEND?100000000:0);
    put64(p+8,n->cycles);put64(p+16,n->elapsed_ns);
    for(i=0;i<98;++i) put_i64(p+24+8*i,n->result[i]);
}
int decode_result(const unsigned char p[RESULT_BYTES],int64_t result[98],Stats *s)
{
    unsigned i;
    s->backend=get32(p);s->clock_hz=get32(p+4);s->cycles=get64(p+8);s->elapsed_ns=get64(p+16);
    if((s->backend!=FPGA_BACKEND&&s->backend!=CPU_BACKEND)||
       s->clock_hz!=(s->backend==FPGA_BACKEND?100000000u:0u)) { errno=EPROTO;return -1; }
    for(i=0;i<98;++i) result[i]=get_i64(p+24+8*i);
    return 0;
}
