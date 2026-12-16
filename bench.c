#define _POSIX_C_SOURCE 200809L
#include "codec.h"
#include "reference.h"
#include <stdio.h>
#include <time.h>
#include <math.h>
#ifdef _WIN32
#include <windows.h>
#endif

#if TOPIC==1
#define encode rm_encode
#define decode rm_decode
#define reference ref_rm
enum { N=128,K=64 };
#elif TOPIC==2
#define encode ebch_encode
#define decode ebch_decode
#define reference ref_bch
enum { N=128,K=64 };
#elif TOPIC==3
#define encode rs_erasure_encode
#define decode rs_erasure_decode
#define reference ref_rs
#elif TOPIC==4
#define encode rs_error_encode
#define decode rs_error_decode
#define reference ref_rs
#else
#error "Compile with -DTOPIC=1, 2, 3 or 4"
#endif

#if TOPIC==3 || TOPIC==4
/* Both RS tasks use the same redundancy. Only the noise bound differs. */
enum { N=1024, K=896, T=N-K, LIMIT=(TOPIC==3 ? T : T/2) };
#endif

enum { ROUNDS=5 };
#if TOPIC<=2
enum { PER_SNR=1024, LEVELS=3, CASES=PER_SNR*LEVELS };
static const double snr_db[LEVELS]={3.0,4.0,5.0};
static int errors[LEVELS];
static int counted;
typedef struct {
    sym data[K], word[N];
    double received[N], snr;
} Sample;
#else
enum { CASES=32 };
typedef struct {
    sym data[K], word[N], received[N], pos[LIMIT];
    int count;
} Sample;
#endif
static Sample samples[CASES];
static sym words[CASES][N], messages[CASES][K];

static uint32_t state;
static uint32_t next_random(void) {
    state^=state<<13; state^=state>>17; state^=state<<5;
    return state;
}
#if TOPIC<=2
/* Marsaglia polar method. Neither random generation nor checking is timed. */
static double uniform_signed(void) {
    return ((double)next_random()+0.5)/2147483648.0-1.0;
}
static void prepare(void) {
    for (int i=0;i<CASES;++i) {
        Sample *s=&samples[i];
        s->snr=snr_db[i%LEVELS];
        for(int j=0;j<K;++j) s->data[j]=(sym)(next_random()>>31);
        reference(s->data,s->word);
        double sigma=pow(10.0,-s->snr/20.0);
        for(int j=0;j<N;j+=2) {
            double x,y,d;
            do {
                x=uniform_signed(); y=uniform_signed(); d=x*x+y*y;
            } while(d>=1.0 || d==0.0);
            double scale=sigma*sqrt(-2.0*log(d)/d);
            s->received[j]=1.0-2.0*s->word[j]+x*scale;
            s->received[j+1]=1.0-2.0*s->word[j+1]+y*scale;
        }
    }
}
#else
static void prepare(void) {
    for (int i=0;i<CASES;++i) {
        Sample *s=&samples[i];
        int maxval=1023;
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
#endif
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
#if TOPIC<=2
static void clean_check(void) {
    sym data[K],word[N],out[K],expected[N];
    double clean[N];
    for(int i=0;i<32;++i) {
        for(int j=0;j<K;++j) data[j]=i<2?(sym)i:(sym)(next_random()>>31);
        reference(data,expected);
        memset(word,0xff,sizeof word);
        encode(N,K,data,word);
        if(!check(i,word,expected,N,"clean encode")) exit(1);
        for(int j=0;j<N;++j) clean[j]=1.0-2.0*expected[j];
        memset(out,0xff,sizeof out);
        decode(N,K,5.0,clean,out);
        if(!check(i,out,data,K,"clean decode")) exit(1);
    }
}
#endif
static double run(int decoding,int start) {
    memset(words,0xff,sizeof words);
    memset(messages,0xff,sizeof messages);
    double begin=now_ns();
    for (int j=0;j<CASES;++j) {
        int i=(j+start)%CASES;
        const Sample *s=&samples[i];
#if TOPIC==1 || TOPIC==2
        if (!decoding) encode(N,K,s->data,words[i]);
        else decode(N,K,s->snr,s->received,messages[i]);
#else
        if (!decoding) encode(N,T,s->data,words[i]);
#if TOPIC==3
        else decode(N,T,s->received,s->pos,s->count,messages[i]);
#else
        else decode(N,T,s->received,messages[i]);
#endif
#endif
    }
    double elapsed=now_ns()-begin;
#if TOPIC<=2
    int failed[LEVELS]={0};
#endif
    for (int i=0;i<CASES;++i) {
        if (decoding) {
#if TOPIC<=2
            for(int j=0;j<K;++j) if(messages[i][j]>1) {
                fprintf(stderr,"invalid bit in frame %d at %d\n",i,j);
                exit(1);
            }
            if(memcmp(messages[i],samples[i].data,sizeof messages[i])) ++failed[i%LEVELS];
#else
            if (!check(i,messages[i],samples[i].data,K,"decode")) exit(1);
#endif
        } else if (!check(i,words[i],samples[i].word,N,"encode")) exit(1);
    }
#if TOPIC<=2
    if(decoding) {
        if(counted && memcmp(failed,errors,sizeof errors)) {
            fprintf(stderr,"inconsistent error counts between timing rounds\n");
            exit(1);
        }
        memcpy(errors,failed,sizeof errors);
        counted=1;
    }
#endif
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
#if TOPIC<=2
    clean_check();
#endif
    run(0,0);
    run(1,0);
    double enc=measure(0);
    double dec=measure(1);
#if TOPIC==1 || TOPIC==2
    printf("{\"N\":%d,\"K\":%d,\"snrDb\":[3,4,5],\"perSnr\":%d,",N,K,PER_SNR);
    printf("\"errors\":[%d,%d,%d],\"fer\":%.10f,",errors[0],errors[1],errors[2],
           (errors[0]+errors[1]+errors[2])/(double)CASES);
#else
    printf("{\"N\":%d,\"T\":%d,",N,T);
#endif
    printf("\"encode\":%.2f,\"decode\":%.2f,\"cases\":%d}\n",enc,dec,CASES);
    return 0;
}
