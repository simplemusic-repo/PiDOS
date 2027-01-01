/* netcard.c -- the network card of the PC: its frames go to the network of the Pi
   (kernel/net/pcnet.c) and come from there, through two rings in memory. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdbool.h>
#include <86box/86box.h>
#include <86box/device.h>
#include <86box/timer.h>
#include <86box/thread.h>
#include <86box/network.h>
#include <86box/plat_unused.h>
#include "pidos.h"
#include "netring.h"

struct pidos_netring pidos_net;                 /* one card */
int slirp_card_num = 2;

typedef struct { netcard_t *card; pc_timer_t timer; } cable_t;

static void
send_all(cable_t *c)
{
    static uint8_t data[NET_MAX_FRAME];
    netpkt_t       p = { data, 0 };
    while (pidos_net.tx_head - pidos_net.tx_tail < PIDOS_NET_TX && network_tx_pop(c->card, &p)) {
        struct pidos_netslot *s = &pidos_net.tx[pidos_net.tx_head % PIDOS_NET_TX];
        int n = p.len < 60 ? 60 : p.len;        /* cards fill up short frames */
        memcpy(s->d, p.data, p.len);
        if (n > p.len) memset(s->d + p.len, 0, n - p.len);
        s->len = n;
        __sync_synchronize();
        pidos_net.tx_head++;
    }
}

static void
poll(void *priv)
{
    cable_t *c = priv;
    timer_on_auto(&c->timer, 250);
    send_all(c);
    while (pidos_net.rx_tail != pidos_net.rx_head) {
        struct pidos_netslot *s = &pidos_net.rx[pidos_net.rx_tail % PIDOS_NET_RX];
        __sync_synchronize();
        if (!network_rx_put(c->card, s->d, s->len < 60 ? 60 : (int) s->len)) break;    /* the PC is slower: TCP slows down then */
        __sync_synchronize();
        pidos_net.rx_tail++;
    }
}

static void notify(void *priv) { send_all(priv); }

static void *
cable_init(const netcard_t *card, const uint8_t *mac, UNUSED(void *priv), UNUSED(char *err))
{
    cable_t *c = calloc(1, sizeof *c);
    c->card = (netcard_t *) card;
    pidos_net.up = 0;
    __sync_synchronize();
    memcpy(pidos_net.mac, mac, 6);
    pidos_net.rx_tail = pidos_net.rx_head;
    pidos_net.tx_head = pidos_net.tx_tail;
    pidos_net.starts++;
    __sync_synchronize();
    pidos_net.up = 1;
    timer_add(&c->timer, poll, c, 0);
    timer_on_auto(&c->timer, 250);
    pidos_log("network card: %02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return c;
}

static void
cable_close(void *priv)
{
    pidos_net.up = 0;
    if (!priv) return;
    timer_stop(&((cable_t *) priv)->timer);
    free(priv);
}

const netdrv_t net_slirp_drv = { notify, cable_init, cable_close, NULL };

/* the other ways of 86Box do not exist here */
static void  no_notify(UNUSED(void *priv)) { }
static void *no_init(UNUSED(const netcard_t *card), UNUSED(const uint8_t *mac), UNUSED(void *priv), char *err) { if (err) err[0] = 0; return NULL; }
static void *null_init(UNUSED(const netcard_t *card), UNUSED(const uint8_t *mac), UNUSED(void *priv), UNUSED(char *err)) { return &slirp_card_num; }
static void  no_close(UNUSED(void *priv)) { }
const netdrv_t net_null_drv   = { no_notify, null_init, no_close, NULL };
const netdrv_t net_pcap_drv   = { no_notify, no_init, no_close, NULL };
const netdrv_t net_switch_drv = { no_notify, no_init, no_close, NULL };
int net_pcap_prepare(UNUSED(netdev_t *d)) { return 0; }
