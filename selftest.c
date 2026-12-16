#include "reference.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    sym data[896]={0},word[1024];
    for (int i=0;i<64;++i) {
        memset(data,0,sizeof data);
        data[i]=1;
        ref_rm(data,word);
        int w=0;
        for (int j=0;j<128;++j) w+=word[j];
        assert(w==(i==0?128:i<8?64:i<29?32:16));
        ref_bch(data,word);
        assert(!memcmp(data,word+63,64*sizeof(sym)));
        int parity=0;
        for (int j=0;j<128;++j) parity^=word[j];
        assert(!parity);
        unsigned x=1;
        for (int r=1;r<=20;++r) {
            x=mul(x,2,0x89,128);
            unsigned v=0;
            for (int j=126;j>=0;--j) v=mul(v,x,0x89,128)^word[j];
            assert(!v);
        }
    }
    memset(data,0,sizeof data);
    data[0]=17; data[1]=1; data[895]=99;
    ref_rs(data,word);
    for (unsigned x=0;x<1024;++x) {
        unsigned a=1;
        for (int j=0;j<895;++j) a=mul(a,x,0x409,1024);
        assert(word[x]==(17^x^mul(99,a,0x409,1024)));
        if (x) {
            for (int j=895;j<1023;++j) a=mul(a,x,0x409,1024);
            assert(a==1);
        }
    }
    puts("PASS: RM, eBCH, RS (erasure and error)");
    return 0;
}
