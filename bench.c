#define _POSIX_C_SOURCE 200809L
#include "codec.h"
#include "reference.h"
#include <stdio.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#endif

#if TOPIC==1
#define encode rm_encode
#define decode rm_decode
#define reference ref_rm
enum { N=128,K=64,LIMIT=7 };
#elif TOPIC==2
#define encode ebch_encode
#define decode ebch_decode
#define reference ref_bch
enum { N=128,K=64,LIMIT=10 };
#elif TOPIC==3
#define encode rs_erasure_encode
#define decode rs_erasure_decode
#define reference ref_rs
enum { N=1024,K=896,LIMIT=128 };
#elif TOPIC==4
#define encode rs_error_encode
#define decode rs_error_decode
#define reference ref_rs
enum { N=1024,K=896,LIMIT=64 };
#else
#error "Compile with -DTOPIC=1, 2, 3 or 4"
#endif

enum { CASES=32, ROUNDS=5 };
typedef struct {
    sym data[K], word[N], received[N], pos[LIMIT];
    int count;
} Sample;
static Sample samples[CASES];
static sym words[CASES][N], messages[CASES][K];

static uint32_t state;
static uint32_t next_random(void) {
    state^=state<<13; state^=state>>17; state^=state<<5;
    return state;
}
static void prepare(void) {
    for (int i=0;i<CASES;++i) {
        Sample *s=&samples[i];
        int maxval=N==128?1:1023;
        for (int j=0;j<K;++j)
            s->data[j]=(sym)(i==0?0:i==1?maxval:(int)(next_random() & maxval));
        reference(s->data,s->word);
        memcpy(s->received,s->word,sizeof s->word);
        s->count=i==0?1:i<=2?LIMIT:1+(int)(next_random()%LIMIT);
        sym pool[N];
        for (int j=0;j<N;++j) pool[j]=(sym)j;
        for (int j=0;j<s->count;++j) {
            int pick=j+(int)(next_random()%(N-j));
            if (j==0 && (i==2 || i==3)) pick=i==2?0:N-1;
            int p=pool[pick];
            pool[pick]=pool[j];
            s->pos[j]=(sym)p;
#if TOPIC==3
            s->received[p]=0;
#else
            s->received[p]^=(sym)(1+next_random()%maxval);
#endif
        }
    }
}
static double now_ns(void) {
#ifdef _WIN32
    LARGE_INTEGER freq,t;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart*1e9/freq.QuadPart;
#else
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC,&t)) abort();
    return t.tv_sec*1e9+t.tv_nsec;
#endif
}
static int check(int i,const sym *actual,const sym *target,int len,const char *name) {
    for (int j=0;j<len;++j) if (actual[j]!=target[j]) {
        fprintf(stderr,"%s failed: case %d, index %d, expected %u, got %u\n",
            name,i,j,(unsigned)target[j],(unsigned)actual[j]);
        return 0;
    }
    return 1;
}
static double run(int decoding,int start) {
    memset(words,0xff,sizeof words);
    memset(messages,0xff,sizeof messages);
    double begin=now_ns();
    for (int j=0;j<CASES;++j) {
        int i=(j+start)%CASES;
        const Sample *s=&samples[i];
        if (!decoding) encode(s->data,words[i]);
        else {
#if TOPIC==3
            decode(s->received,s->pos,s->count,messages[i]);
#else
            decode(s->received,messages[i]);
#endif
        }
    }
    double elapsed=now_ns()-begin;
    for (int i=0;i<CASES;++i) {
        if (decoding) {
            if (!check(i,messages[i],samples[i].data,K,"decode")) exit(1);
        } else if (!check(i,words[i],samples[i].word,N,"encode")) exit(1);
    }
    return elapsed/CASES;
}
static double measure(int decoding) {
    double values[ROUNDS];
    for (int r=0;r<ROUNDS;++r) {
        double t=run(decoding,7*r);
        int j=r;
        while (j && values[j-1]>t) { values[j]=values[j-1]; --j; }
        values[j]=t;
    }
    return values[ROUNDS/2];
}
int main(int argc,char **argv) {
    state=argc>1?(uint32_t)strtoul(argv[1],NULL,10):20261216u;
    if (!state) return 2;
    prepare();
    run(0,0);
    run(1,0);
    double enc=measure(0);
    double dec=measure(1);
    printf("{\"encode\":%.2f,\"decode\":%.2f,\"cases\":%d}\n",enc,dec,CASES);
    return 0;
}
