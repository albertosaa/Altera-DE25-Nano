#ifndef DISTRIBUTED_MATRIX_H
#define DISTRIBUTED_MATRIX_H
#include <stddef.h>
#include <stdint.h>

enum { N=14, TILE=7, CELLS=196, HALF=98, BLOCK=49,
       FPGA_BACKEND=1, CPU_BACKEND=2, MAX_REPEATS=1000000,
       MSG_WORK=1, MSG_READY=2, MSG_GO=3, MSG_RESULT=4, MSG_ERROR=5,
       WORK_BYTES=592, RESULT_BYTES=808 };
#define DEFAULT_BASE UINT64_C(0x20012000)
#define FPGA_ID UINT32_C(0x4d4d0e02)

typedef struct {
    const char *address;
    uint16_t port;
    uint64_t base;
    uint32_t repeats, seed;
    int backend, timeout, once, has_seed;
} Options;
typedef struct {
    int backend, fd;
    void *mapping;
    size_t map_size;
    volatile uint32_t *regs;
    int16_t a[2][49], b[2][49];
    uint32_t repeats;
} Accelerator;
typedef struct {
    Accelerator accel;
    int16_t rows[98], b[196];
    int64_t result[98];
    uint64_t cycles, elapsed_ns;
} Node;
typedef struct { uint32_t type, id, bytes; } Header;
typedef struct {
    uint32_t backend, clock_hz;
    uint64_t cycles, elapsed_ns;
} Stats;

int options_parse(int argc, char **argv, Options *o, int bob);
uint64_t now_ns(void);
int random_inputs(int16_t a[196], int16_t b[196], const Options *o);
void multiply14(const int16_t a[196], const int16_t b[196], int64_t c[196]);
void multiply7(const int16_t a[49], const int16_t b[49], int64_t c[49]);
void node_init_data(Node *n, const int16_t rows[98], const int16_t b[196]);
int node_prepare(Node *n, unsigned round);
int node_execute(Node *n);
int accel_open(Accelerator *a, const Options *o);
void accel_close(Accelerator *a);
int accel_load(Accelerator *a, unsigned unit, const int16_t x[49], const int16_t y[49]);
int accel_run(Accelerator *a, int64_t result[2][49], uint32_t *cycles);

void put32(unsigned char *p, uint32_t x);
uint32_t get32(const unsigned char *p);
void put64(unsigned char *p, uint64_t x);
uint64_t get64(const unsigned char *p);
void put_i16(unsigned char *p, int16_t x);
int16_t get_i16(const unsigned char *p);
void put_i64(unsigned char *p, int64_t x);
int64_t get_i64(const unsigned char *p);
int net_read(int fd, void *data, size_t bytes);
int net_send(int fd, uint32_t type, uint32_t id, const void *payload, uint32_t bytes);
int net_header(int fd, Header *h);
int net_expect(int fd, uint32_t type, uint32_t id, uint32_t bytes);
void net_error(int fd, uint32_t id, const char *message);
int net_connect(const Options *o);
int net_listen(const Options *o);
int net_configure(int fd, int timeout);
void encode_work(unsigned char p[WORK_BYTES], const int16_t rows[98], const int16_t b[196], uint32_t repeats);
int decode_work(const unsigned char p[WORK_BYTES], int16_t rows[98], int16_t b[196], uint32_t *repeats);
void encode_result(unsigned char p[RESULT_BYTES], const Node *n);
int decode_result(const unsigned char p[RESULT_BYTES], int64_t result[98], Stats *s);
#endif
