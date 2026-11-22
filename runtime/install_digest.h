#ifndef GRKIT_INSTALL_DIGEST_H
#define GRKIT_INSTALL_DIGEST_H
/* SHA-256 (FIPS 180-4). Used only to verify the pinned GRMod probe image in
   its read-only memory mapping. No firmware call or dynamic allocation. */
static u32 digest_ror(u32 x,u32 n) { return (x>>n)|(x<<(32-n)); }
static void digest_sha256(const volatile u8 *src,u32 size,u32 out[8])
{
    static const u32 constants[64]={
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    static const u32 initial[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    /* The padded position may be larger than a u32 file size. */
    unsigned long long pos=0, end=((unsigned long long)size+72)&~63ULL, bits=(unsigned long long)size*8;
    for(u32 i=0;i<8;++i) out[i]=initial[i];
    while(pos<end) {
        u32 w[16];
        for(u32 j=0;j<16;++j) {
            u32 v=0;
            for(u32 k=0;k<4;++k,++pos) {
                u32 byte=0;
                if(pos<size) byte=src[(u32)pos];
                else if(pos==size) byte=128;
                else if(pos>=end-8) byte=(u32)(bits>>(8*(u32)(end-1-pos)))&255;
                v=(v<<8)|byte;
            }
            w[j]=v;
        }
        u32 a=out[0],b=out[1],c=out[2],d=out[3],e=out[4],f=out[5],g=out[6],h=out[7];
        for(u32 i=0;i<64;++i) {
            if(i>=16) {
                u32 x=w[(i-15)&15],y=w[(i-2)&15];
                w[i&15]+=w[(i-7)&15]+(digest_ror(x,7)^digest_ror(x,18)^(x>>3))+
                    (digest_ror(y,17)^digest_ror(y,19)^(y>>10));
            }
            u32 t=h+(digest_ror(e,6)^digest_ror(e,11)^digest_ror(e,25))+((e&f)^(~e&g))+constants[i]+w[i&15];
            u32 u=(digest_ror(a,2)^digest_ror(a,13)^digest_ror(a,22))+((a&b)^(a&c)^(b&c));
            h=g; g=f; f=e; e=d+t; d=c; c=b; b=a; a=t+u;
        }
        out[0]+=a; out[1]+=b; out[2]+=c; out[3]+=d;
        out[4]+=e; out[5]+=f; out[6]+=g; out[7]+=h;
    }
}
#endif
