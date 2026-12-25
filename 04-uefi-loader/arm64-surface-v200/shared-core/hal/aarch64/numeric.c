#include "numeric.h"
#include "../../numeric_backend.h"

static int finite32(float f) {
    union {float f; uint32_t u;} v; v.f=f;
    return (v.u & 0x7f800000u)!=0x7f800000u;
}
static int valid_k(uint64_t k) { return k && k<=ARM_Q8_MAX_K && k%32==0; }
static int signed_byte(unsigned w) { return w<128?(int)w:(int)w-256; }
static int8_t round_q8(float f) {
    /* Round-to-nearest-even independent of the integer conversion mode. */
    if(f>=127.0f) return 127;
    if(f<=-127.0f) return -127;
    int i=(int)f;
    float frac=f-(float)i;
    if(frac>0.5f || (frac==0.5f && i%2)) ++i;
    if(frac< -0.5f || (frac== -0.5f && i%2)) --i;
    return (int8_t)i;
}
int arm_q8_prepare(struct arm_q8_input *p,const float *x,uint64_t k) {
    if(!p) return 0;
    p->k=0; /* Invalid/failed prep cannot be reused. */
    if(!x || !valid_k(k)) return 0;
    for(uint64_t b=0;b<k/32;b++) {
        float mx=0;
        for(unsigned j=0;j<32;j++){
            float f=x[b*32+j];
            if(!finite32(f))return 0;
            if(f<0)f=-f;
            if(f>mx)mx=f;
        }
        float s=mx*(1.0f/127.0f);
        p->scale[b]=s;
        /* Divide before multiply avoids overflow of 127/max for tiny blocks.
           At subnormal scale, loss is inherent to storing a float32 scale. */
        for(unsigned j=0;j<32;j++)
            p->q[b*32+j]=s?round_q8((x[b*32+j]/mx)*127.0f):0;
    }
    p->k=k;
    return 1;
}
int arm_q8_range(const struct arm_q8_input *p,const void *weights,uint64_t bytes,
                 float *out,uint64_t count,uint64_t first,uint64_t last,unsigned fp16){
    if(!p||!weights||!out||!valid_k(p->k)||fp16>1||first>last||last>count||
       last>UINT64_MAX/sizeof(float))return 0;
    uint64_t k=p->k,stride=k+k/32*(fp16?2:4);
    if(last>bytes/stride)return 0;
    const unsigned char *w=(const unsigned char*)weights;
    /* Validated ASMBIN weights are assumed finite. Reject invalid scales
       before changing output, including for a partial row partition. */
    for(uint64_t r=first;r<last;r++)
        for(uint64_t b=0;b<k/32;b++)
            if(!finite32(num_scale(w+r*stride+k+b*(fp16?2:4),fp16)))return 0;
    for(uint64_t r=first;r<last;r++){
        const unsigned char *row=w+r*stride;
        float sum=0;
        for(uint64_t b=0;b<k/32;b++){
            int32_t dot=arm_dot_i8_32((const int8_t *)(row+b*32),p->q+b*32);
            float scale=num_scale(row+k+b*(fp16?2:4),fp16)*p->scale[b];
            sum+=(float)dot*scale;
        }
        out[r]=sum;
    }
    return 1;
}
int arm_q8_dequant(const void *data,uint64_t bytes,float *out,uint64_t k,unsigned fp16){
    if(!data||!out||!valid_k(k)||fp16>1||bytes<k+k/32*(fp16?2:4))return 0;
    const unsigned char *row=data;
    for(uint64_t b=0;b<k/32;b++)
        if(!finite32(num_scale(row+k+b*(fp16?2:4),fp16)))return 0;
    for(uint64_t b=0;b<k/32;b++){
        float s=num_scale(row+k+b*(fp16?2:4),fp16);
        for(unsigned j=0;j<32;j++)out[b*32+j]=(float)signed_byte(row[b*32+j])*s;
    }
    return 1;
}
#ifdef ARM64_PORTABLE_TEST
/* Only for host-side algorithm testing when an ARM CPU is unavailable.
   Production/ARM native test links the actual .S unit instead. */
int32_t arm_dot_i8_32(const int8_t *a,const int8_t *b){
    int32_t s=0;for(unsigned i=0;i<32;i++)s+=(int32_t)a[i]*b[i];return s;
}
float arm_sqrt_f32(float x){return __builtin_sqrtf(x);}
#endif
