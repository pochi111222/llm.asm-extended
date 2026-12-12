#ifndef GEMMA_PROFILE_H
#define GEMMA_PROFILE_H
/* Numeric model IDs match CONFIG.INI, not menu position. */
static inline unsigned model_profile(unsigned version,unsigned dim,unsigned layers){
 if(version==3&&dim==640&&layers==18)return 2;
 if(version==3&&dim==1152&&layers==26)return 3;
 if(version==4&&dim==2560&&layers==34)return 4;
 if((version==1||version==2)&&dim==2048&&layers==28)return 1;
 return 0;
}
static inline int gemma_v4_prefix(const unsigned *h){
 return h[1]==4&&model_profile(h[1],h[2],h[4])==4&&h[3]==10240&&h[5]==8&&h[6]==4&&h[7]==256&&h[8]==262208&&h[9]==2048&&h[15]==7&&h[28]==2&&h[29]==1024;
}
#endif
