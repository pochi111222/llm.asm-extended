#ifndef BM607_MOK_GUARD_H
#define BM607_MOK_GUARD_H
#include <stdint.h>
#include <stddef.h>
static const unsigned char bm_x509_guid[16]={0xa1,0x59,0xc0,0xa5,0xe4,0x94,0xa7,0x4a,0x87,0xb5,0xab,0x15,0x5c,0x2b,0xf0,0x72};
static inline uint32_t bm_u32(const unsigned char *p){
 return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static inline int bm_eq(const unsigned char *a,const unsigned char *b,size_t n){
 for(size_t i=0;i<n;i++)if(a[i]!=b[i])return 0;
 return 1;
}
/* EFI_SIGNATURE_LIST: type GUID, list size, header size, signature size,
 * optional header, array of owner GUID + signature. Match a complete DER
 * certificate, never merely a substring; malformed lists are rejected. */
static inline int bm_mok_contains(const unsigned char *p,size_t n,const unsigned char *der,size_t d){
 int found=0;
 if(!p||!der||!d)return 0;
 while(n){
  if(n<28)return 0;
  uint32_t total=bm_u32(p+16),header=bm_u32(p+20),sig=bm_u32(p+24);
  if(total<28||total>n||header>total-28||sig<16||
     (total-28-header)%sig)return 0;
  if(bm_eq(p,bm_x509_guid,16)&&sig-16==d){
   for(size_t pos=28+header;pos<total;pos+=sig)
    if(bm_eq(p+pos+16,der,d))found=1;
  }
  p+=total;n-=total;
 }
 return found;
}
#endif
