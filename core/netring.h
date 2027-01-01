/* netring.h -- Ethernet frames between the network card of the PC (netcard.c)
   and the network of the Pi (kernel/net/pcnet.c). Who writes a ring fills the
   slot [head % N] and counts head up; who reads it takes [tail % N]. */
#ifndef NETRING_H
#define NETRING_H
#include <stdint.h>
#define PIDOS_NET_RX    64u
#define PIDOS_NET_TX    32u
#define PIDOS_NET_FRAME 1536u
struct pidos_netslot { uint32_t len; uint8_t d[PIDOS_NET_FRAME]; };
struct pidos_netring {
    volatile uint32_t up;                       /* there is a card */
    volatile uint32_t starts;                   /* counts up when the PC starts */
    volatile uint32_t rx_head, rx_tail;         /* to the PC */
    volatile uint32_t tx_head, tx_tail;         /* from it */
    volatile uint32_t rx_drop;
    uint8_t           mac[6];
    struct pidos_netslot rx[PIDOS_NET_RX], tx[PIDOS_NET_TX];
};
#ifdef __cplusplus
extern "C"
#endif
extern struct pidos_netring pidos_net;
#endif
