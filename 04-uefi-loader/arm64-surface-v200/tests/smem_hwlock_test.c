#include "smem_setup.h"
#include <assert.h>
#include <stdio.h>
static uint32_t owner;
static unsigned writes;
static uint64_t tick;
static int rd(void *o,uint64_t a,uint32_t *v){(void)o;assert(a==BM_SMEM_LOCK);*v=owner;return 1;}
static int wr(void *o,uint64_t a,uint32_t v){(void)o;assert(a==BM_SMEM_LOCK);writes++;assert(v<=1);if(!owner&&v==1)owner=1;else if(owner==1&&!v)owner=0;else assert(0);return 1;}
static uint64_t now(void *o){(void)o;return tick++;}
int main(void){
 struct bm_io i={0,rd,wr,now,10};struct bm_smem_hwlock s={0};
 assert(bm_smem_lock_acquire(&s,&i)==BM_OK&&s.held&&owner==1&&writes==1);
 assert(bm_smem_lock_release(&s,&i)==BM_OK&&!s.held&&!owner&&writes==2);
 owner=2;assert(bm_smem_lock_acquire(&s,&i)==BM_TIMEOUT&&!s.held&&writes==2);
 owner=1;assert(bm_smem_lock_acquire(&s,&i)==BM_DRIFT&&s.failed&&writes==2);
 puts("PASS SMEM lock #3 exact address, APSS owner 1, foreign/stale owner never overwritten; fixture only");
}
