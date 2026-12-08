#ifndef NET_NIC_H
#define NET_NIC_H
/* Nonblocking Ethernet interface: 1 success, 0 would block, -1 error.
 * RX copies into caller storage; TX copies before returning success. */
struct net_nic { void *ctx; int (*send)(void *,const void *,unsigned); int (*receive)(void *,void *,unsigned,unsigned *); unsigned char mac[6]; };
#define NET_FRAME_MAX 1514U
#endif
