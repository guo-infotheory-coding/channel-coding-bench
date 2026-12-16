/* Reference encoders only. Coefficients and bit indices start at degree zero. */
#ifndef CHANNEL_REFERENCE_H
#define CHANNEL_REFERENCE_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef uint16_t sym;
static int weight(unsigned m) {
    int n=0;
    for (;m;m&=m-1) ++n;
    return n;
}
static void ref_rm(const sym *d,sym *w) {
    int k=0;
    memset(w,0,128*sizeof *w);
    for (int degree=0;degree<=3;++degree)
        for (int mask=0;mask<128;++mask)
            if (weight(mask)==degree && d[k++])
                for (int x=0;x<128;++x) w[x]^=(x&mask)==mask;
}
static unsigned mul(unsigned a,unsigned b,unsigned poly,unsigned size) {
    unsigned v=0;
    for (;b;b>>=1) {
        if (b&1) v^=a;
        a<<=1;
        if (a&size) a^=poly;
    }
    return v;
}
static sym generator[64];
static void init_bch(void) {
    /* Union of binary cyclotomic cosets of 1..20, modulo 127. */
    int used[127]={0},degree=0;
    for (int i=1;i<=20;++i)
        for (int j=i;!used[j];j=2*j%127) used[j]=1;
    generator[0]=1;
    unsigned root=1;
    for (int e=0;e<127;++e,root=mul(root,2,0x89,128)) {
        if (!used[e]) continue;
        if (++degree>63) abort();
        for (int j=degree;j>=0;--j)
            generator[j]=(sym)(mul(generator[j],root,0x89,128)^(j?generator[j-1]:0));
    }
    if (degree!=63 || root!=1) abort();
    for (int j=0;j<=63;++j) if (generator[j]>1) abort();
}
static void ref_bch(const sym *d,sym *w) {
    if (!generator[0]) init_bch();
    sym rem[127]={0};
    memcpy(rem+63,d,64*sizeof *d);
    for (int i=126;i>=63;--i)
        if (rem[i]) for (int j=0;j<=63;++j) rem[i-63+j]^=generator[j];
    memcpy(w,rem,63*sizeof *w);
    memcpy(w+63,d,64*sizeof *d);
    w[127]=0;
    for (int i=0;i<127;++i) w[127]^=w[i];
}
static void ref_rs(const sym *d,sym *w) {
    static sym product[1024][1024];
    if (!product[1][1])
        for (unsigned i=0;i<1024;++i)
            for (unsigned j=0;j<1024;++j) product[i][j]=(sym)mul(i,j,0x409,1024);
    for (int x=0;x<1024;++x) {
        sym v=0;
        for (int i=895;i>=0;--i) v=product[x][v]^d[i];
        w[x]=v;
    }
}
#endif
