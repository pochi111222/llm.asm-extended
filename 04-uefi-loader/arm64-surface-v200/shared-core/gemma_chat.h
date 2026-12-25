#ifndef GEMMA_CHAT_H
#define GEMMA_CHAT_H
#include "gemma_tokenizer.h"
typedef struct { unsigned role; const unsigned char *text; size_t len; } GTMessage;
/* roles: 0=user, 1=assistant, 2=system (first only). Caller owns buffers. */
int gt_chat_render(const GTMessage*,size_t,int,unsigned char*,size_t);
#endif
