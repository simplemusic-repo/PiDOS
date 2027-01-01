/* pcnet_host.h -- kernel/net/pcnet.c on a Linux computer: the WLAN is a tap
   device (TAP=name), so that the PC can be tried with real servers.
   Included by pcnet.c instead of lwIP. */
#include <stdio.h>
#include <stdlib.h>
#include <arpa/inet.h>
typedef uint16_t u16_t;
typedef struct { uint32_t a; } ip4_addr_t;
typedef ip4_addr_t ip_addr_t;
struct pbuf { int len; uint8_t d[2000]; };
struct netif { ip4_addr_t ip; int (*output)(struct netif *, struct pbuf *, const ip4_addr_t *); };
#define netif_ip4_addr(n) (&(n)->ip)
#define ip4_addr_get_u32(p) ((p)->a)
#define ip4_addr_set_u32(p, v) ((p)->a = (v))
#define ip_2_ip4(p) (p)
#define ip_addr_isany(p) ((p)->a == 0)
#define lwip_ntohl ntohl
#define lwip_htonl htonl
#define PBUF_IP 0
#define PBUF_RAM 0
static inline struct pbuf *pbuf_alloc(int l, u16_t n, int t) { (void) l; (void) t; struct pbuf *p = malloc(sizeof *p); p->len = n; return p; }
static inline void pbuf_take(struct pbuf *p, const void *d, u16_t n) { memcpy(p->d, d, n); }
static inline void pbuf_free(struct pbuf *p) { free(p); }
const ip_addr_t *dns_getserver(int i);
const uint8_t *bm_wlan_mac(void);
int bm_wlan_tx(const uint8_t *e, uint32_t n);
uint32_t bm_wlan_ms(void);
