// Every vector helper of recomp_simd.h against its lane-by-lane definition (run on arm64; elsewhere both are the same).
#define ADDR(va) ((uintptr_t)(va))
#include <cstdint>
#include <initializer_list>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include "recomp32/recomp_simd.h"
#include "../../runtime/common/movie_row.h"
RECOMP_TLS V128 g_xmm[8];RECOMP_TLS uint32_t g_mxcsr;
static int failures=0;
static uint64_t next(){static uint64_t x=88172645463325252ull;x^=x<<13;x^=x>>7;x^=x<<17;return x;}
static V128 sample(){static const uint16_t edge[]={0,1,0x7f,0x80,0xff,0x100,0x7fff,0x8000,0x8001,0xffff,0xff80,0xff7f};V128 v;
    for(auto& w:v.u16){const uint64_t r=next();w=r&1?uint16_t(r>>16):edge[(r>>8)%12];}if(next()%8==0)v.u32[0]=0x80008000u;return v;}
template<class N,class R>void check(const char* name,unsigned bytes,N neon,R ref){for(int i=0;i<20000;++i){const V128 d=sample(),s=i%16?sample():d;
    const V128 want=ref(d,s);V128 got;simdv_setx(&got,neon(simdv_x(&d),simdv_x(&s)));
    if(std::memcmp(&want,&got,bytes)){++failures;std::printf("[FAIL] %s\n",name);return;}}}
#define CHECK2(n) check(#n,sizeof(#n)>4&&!std::strcmp(#n+sizeof(#n)-4,"_64")?8:16,[](SIMDV d,SIMDV s){return simdv_##n(d,s);},[](V128 d,V128 s){return simd_##n##_ref(d,s);});
#define CHECKS(n) for(uint64_t c:{0ull,1ull,2ull,4ull,7ull,8ull,15ull,16ull,17ull,31ull,32ull,48ull,63ull,64ull,255ull,0x100000000ull})check(#n,16,[c](SIMDV d,SIMDV){return simdv_##n(d,c);},[c](V128 d,V128){return simd_##n##_ref(d,c);});
static void checkMovieRow(bool plain){static int16_t ty[1024],tu[1024],tv[1024];static uint8_t y[2048],u[1024],v[1024],want[8200],got[8200];
    for(int round=0;round<400;++round){
        for(int i=0;i<1024;++i){ty[i]=i%4==3?255:i/4;tu[i]=i%4==3?0:int16_t(next()%700)-350;tv[i]=i%4==3?0:int16_t(next()%700)-350;}
        if(!plain)ty[next()%1024]+=1;
        for(auto& b:y)b=uint8_t(next());for(auto& b:u)b=uint8_t(next());for(auto& b:v)b=uint8_t(next());
        const uint32_t pairs=1+uint32_t(next()%1024);std::memset(want,0x5a,sizeof want);std::memset(got,0x5a,sizeof got);
        const MovieRow r{y,u,v,ty,tu,tv};movie_row_ref(want,&r,pairs);movie_row(got,&r,pairs);
        if(std::memcmp(want,got,sizeof want)){++failures;std::printf("[FAIL] movie row (plain luma %d, %u pairs)\n",plain,pairs);return;}}}
int main(){
    checkMovieRow(true);checkMovieRow(false);
    CHECK2(paddb)
    CHECK2(psubb)
    CHECK2(paddw)
    CHECK2(psubw)
    CHECK2(paddd)
    CHECK2(psubd)
    CHECK2(paddq)
    CHECK2(psubq)
    CHECK2(paddsb)
    CHECK2(psubsb)
    CHECK2(paddusb)
    CHECK2(psubusb)
    CHECK2(paddsw)
    CHECK2(psubsw)
    CHECK2(paddusw)
    CHECK2(psubusw)
    CHECK2(pcmpeqb)
    CHECK2(pcmpgtb)
    CHECK2(pcmpeqw)
    CHECK2(pcmpgtw)
    CHECK2(pcmpeqd)
    CHECK2(pcmpgtd)
    CHECK2(pmullw)
    CHECK2(pmulhw)
    CHECK2(pmulhuw)
    CHECK2(pmaxsw)
    CHECK2(pminsw)
    CHECK2(pmaxub)
    CHECK2(pminub)
    CHECK2(pavgb)
    CHECK2(pavgw)
    CHECK2(pmaddwd)
    CHECK2(packsswb)
    CHECK2(packsswb_64)
    CHECK2(packuswb)
    CHECK2(packuswb_64)
    CHECK2(packssdw)
    CHECK2(packssdw_64)
    CHECK2(punpcklbw)
    CHECK2(punpckhbw)
    CHECK2(punpckhbw_64)
    CHECK2(punpcklwd)
    CHECK2(punpckhwd)
    CHECK2(punpckhwd_64)
    CHECK2(punpckldq)
    CHECK2(punpckhdq)
    CHECK2(punpckhdq_64)
    CHECK2(punpcklqdq)
    CHECK2(punpckhqdq)
    CHECK2(and)
    CHECK2(or)
    CHECK2(xor)
    CHECK2(andn)
    CHECKS(psllw)
    CHECKS(psrlw)
    CHECKS(psraw)
    CHECKS(pslld)
    CHECKS(psrld)
    CHECKS(psrad)
    CHECKS(psllq)
    CHECKS(psrlq)
    std::printf(failures?"%d failed\n":"[PASS] vector helpers\n",failures);return failures!=0;
}
