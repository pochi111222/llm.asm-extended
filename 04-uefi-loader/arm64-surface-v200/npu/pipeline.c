#include "pipeline.h"
void pipeline_init(struct pipeline *p){ *p=(struct pipeline){0}; }
enum result pipeline_tick(struct pipeline *p,const struct ops *o,uint64_t now,uint64_t budget){
 if(p->failed)return ERROR;
 if(p->done)return OK;
 if(!o||!o->start||!o->poll)return UNAVAILABLE;
 if(now<p->last||!budget||budget>UINT64_MAX-now||(p->started&&now>=p->deadline)){p->failed=1;return ERROR;}
 p->last=now;
 enum result r;
 if(!p->started){p->deadline=now+budget;p->started=1;r=o->start(o->ctx,(enum stage)p->stage);}
 else r=o->poll(o->ctx,(enum stage)p->stage);
 if(r==WAIT)return WAIT;
 if(r!=OK){p->failed=1;return r==UNAVAILABLE?UNAVAILABLE:ERROR;}
 p->started=0;
 if(++p->stage==STAGES){p->done=1;return OK;}
 return WAIT;
}
