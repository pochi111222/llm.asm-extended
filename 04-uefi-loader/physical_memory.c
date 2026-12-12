#include "physical_memory.h"
#define MAX (~0ULL)
void pm_init(struct pm_state *s) { s->nf=0; s->nu=0; }
/* Sorted, disjoint extents; merge adjacent ranges without losing capacity. */
static int insert(struct pm_range *r,unsigned *n,pm_addr a,pm_addr b) {
    unsigned i=0; while(i<*n && r[i].end<=a) ++i;
    if(i<*n && r[i].base<b && r[i].end>a) return 0;
    int left=i && r[i-1].end==a, right=i<*n && r[i].base==b;
    if(left && right){r[i-1].end=r[i].end; for(unsigned j=i+1;j<*n;j++)r[j-1]=r[j]; --*n;}
    else if(left)r[i-1].end=b;
    else if(right)r[i].base=a;
    else {if(*n==PM_CAP)return 0; for(unsigned j=*n;j>i;j--)r[j]=r[j-1];r[i]=(struct pm_range){a,b};++*n;}
    return 1;
}
int pm_add(struct pm_state *s,pm_addr a,pm_addr b){
    /* Only during initialization; reservations must already be excluded. */
    if(s->nu || a>=b || ((a|b)&(PM_PAGE-1)))return 0;
    return insert(s->free,&s->nf,a,b);
}
int pm_alloc_below(struct pm_state *s,pm_addr pages,pm_addr align,pm_addr limit,pm_addr *out){
    if(!out||!pages||pages>MAX/PM_PAGE||align<PM_PAGE||(align&(align-1))||s->nu==PM_CAP||s->nf+s->nu>=PM_CAP-1)return 0;
    pm_addr bytes=pages*PM_PAGE, best=0, span=0; int idx=-1;
    for(unsigned i=0;i<s->nf;i++){
        struct pm_range r=s->free[i]; if(r.base>MAX-(align-1))continue;
        pm_addr a=(r.base+align-1)&~(align-1);
        if(a>=r.end||bytes>r.end-a||a>=limit||bytes>limit-a)continue;
        if(a>r.base&&a+bytes<r.end&&s->nf==PM_CAP)continue;
        /* Prefer high memory, then largest extent. */
        if(idx<0||(a>=0x100000000ULL&&best<0x100000000ULL)||
           ((a>=0x100000000ULL)==(best>=0x100000000ULL)&&r.end-r.base>span)){
            idx=(int)i;best=a;span=r.end-r.base;
        }
    }
    if(idx<0)return 0;
    unsigned i=(unsigned)idx;pm_addr end=best+bytes;struct pm_range r=s->free[i];
    if(best==r.base&&end==r.end){for(unsigned j=i+1;j<s->nf;j++)s->free[j-1]=s->free[j];--s->nf;}
    else if(best==r.base)s->free[i].base=end;
    else if(end==r.end)s->free[i].end=best;
    else {for(unsigned j=s->nf;j>i+1;j--)s->free[j]=s->free[j-1];s->free[i].end=best;s->free[i+1]=(struct pm_range){end,r.end};++s->nf;}
    s->used[s->nu++]=(struct pm_range){best,end};*out=best;return 1;
}
int pm_alloc(struct pm_state *s,pm_addr pages,pm_addr align,pm_addr *out){return pm_alloc_below(s,pages,align,MAX,out);}
int pm_release(struct pm_state *s,pm_addr a,pm_addr pages){
    if(!pages||pages>MAX/PM_PAGE||a>MAX-pages*PM_PAGE)return 0;
    pm_addr b=a+pages*PM_PAGE;
    for(unsigned i=0;i<s->nu;i++)if(s->used[i].base==a&&s->used[i].end==b){
        if(!insert(s->free,&s->nf,a,b))return 0;
        s->used[i]=s->used[--s->nu];return 1;
    }
    return 0;
}
pm_addr pm_free_bytes(const struct pm_state *s){pm_addr n=0;for(unsigned i=0;i<s->nf;i++)n+=s->free[i].end-s->free[i].base;return n;}

int pm_alloc_up_to(struct pm_state *s,pm_addr max_pages,pm_addr align,pm_addr *out,pm_addr *actual_pages){
    if(!s||!out||!actual_pages||out==actual_pages||!max_pages||max_pages>MAX/PM_PAGE||align<PM_PAGE||(align&(align-1)))return 0;
    if(pm_alloc(s,max_pages,align,out)){*actual_pages=max_pages;return 1;}
    pm_addr best=0;
    for(unsigned i=0;i<s->nf;i++){
        struct pm_range r=s->free[i];if(r.base>MAX-(align-1))continue;
        pm_addr a=(r.base+align-1)&~(align-1);
        if(a>=r.end)continue;
        pm_addr n=(r.end-a)/PM_PAGE;
        if(n>best)best=n;
    }
    if(!best||best>=max_pages||!pm_alloc(s,best,align,out))return 0;
    *actual_pages=best;return 1;
}
void pm_get_stats(const struct pm_state *s,struct pm_stats *out){
    *out=(struct pm_stats){0};out->free_extents=s->nf;out->used_extents=s->nu;
    for(unsigned i=0;i<s->nf;i++){
        pm_addr a=s->free[i].base,b=s->free[i].end,span=b-a;
        if(a<0x100000000ULL)out->low_bytes+=(b<0x100000000ULL?b:0x100000000ULL)-a;
        if(b>0x100000000ULL)out->high_bytes+=b-(a>0x100000000ULL?a:0x100000000ULL);
        if(span>out->largest_bytes)out->largest_bytes=span;
    }
}
