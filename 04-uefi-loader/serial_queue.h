#ifndef SERIAL_QUEUE_H
#define SERIAL_QUEUE_H
/* BSP-only UART receive staging. On hardware or software overrun discard the
 * damaged line and report an error at its next delimiter, never execute a
 * partially received command. 256 is an out-of-band damaged-line marker. */
#define SERIAL_QUEUE_CAP 8192U
#define SERIAL_QUEUE_ERROR 256U
struct serial_queue {unsigned short data[SERIAL_QUEUE_CAP]; unsigned read,used,dropping,errors;};
static inline void serial_queue_push(struct serial_queue *q,unsigned c,int bad){
 if(bad||q->used==SERIAL_QUEUE_CAP){q->read=q->used=0;q->dropping=1;q->errors++;}
 if(q->dropping){if(!bad&&(c==10||c==13)){q->data[0]=SERIAL_QUEUE_ERROR;q->read=0;q->used=1;q->dropping=0;}return;}
 q->data[(q->read+q->used)%SERIAL_QUEUE_CAP]=(unsigned short)c;q->used++;
}
static inline int serial_queue_pop(struct serial_queue *q,unsigned *c){if(!q->used)return 0;*c=q->data[q->read];q->read=(q->read+1)%SERIAL_QUEUE_CAP;q->used--;return 1;}
#endif
