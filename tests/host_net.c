/* host_net.c -- the network of the PC for tests/host.c: TAP=name sends it to a tap device.
   The Pi has the address 192.168.77.2 there, the computer 192.168.77.1. */
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#define PIDOS_NET_HOST_TEST
#define BM_NET_HOST_TEST
#include "../kernel/net/pcnet.c"
#include <linux/if.h>
#include <linux/if_tun.h>

static int fd = -1;
static const uint8_t mac[6] = { 0xB8, 0x27, 0xEB, 1, 2, 3 };
static uint8_t peer[6];
static ip_addr_t dns;
static struct netif nif;
void kprintf(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); }
const ip_addr_t *dns_getserver(int i) { (void) i; return &dns; }
const uint8_t *bm_wlan_mac(void) { return mac; }
int bm_wlan_tx(const uint8_t *e, uint32_t n) { return write(fd, e, n) == (long) n; }
uint32_t bm_wlan_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000u + t.tv_nsec / 1000000; }
struct netif *bm_net_nif(void) { return fd >= 0 && peer[0] | peer[5] ? &nif : 0; }
static int out(struct netif *n, struct pbuf *p, const ip4_addr_t *to)
{
    (void) n; (void) to;
    uint8_t f[2100]; memcpy(f, peer, 6); memcpy(f + 6, mac, 6); f[12] = 8; f[13] = 0; memcpy(f + 14, p->d, p->len);
    return write(fd, f, p->len + 14) > 0;
}
static void arp_to(int op, const uint8_t *mto, uint32_t ip)
{
    uint8_t f[42] = { 0 };
    memcpy(f, op == 1 ? bcast : mto, 6); memcpy(f + 6, mac, 6); wr16(f + 12, 0x806); wr16(f + 14, 1); wr16(f + 16, 0x800); f[18] = 6; f[19] = 4; wr16(f + 20, op);
    memcpy(f + 22, mac, 6); wr32(f + 28, 0xC0A84D02); if (op == 2) memcpy(f + 32, mto, 6); wr32(f + 38, ip);
    if (write(fd, f, 42) < 0) perror("tap");
}
static void *loop(void *x)
{
    (void) x; uint32_t asked = 0;
    for (;;) {
        uint8_t f[2000]; long n;
        pcnet_poll();
        while ((n = read(fd, f, sizeof f)) > 0) {
            if (rd16(f + 12) == 0x806 && rd32(f + 38) == 0xC0A84D02) {
                memcpy(peer, f + 22, 6);
                if (rd16(f + 20) == 1) arp_to(2, f + 22, rd32(f + 28));
                if (!lan_mode) continue;
            }
            pcnet_from_wlan(f, n);
        }
        if (!(peer[0] | peer[5]) && bm_wlan_ms() - asked > 500) { asked = bm_wlan_ms(); arp_to(1, 0, 0xC0A84D01); }
        usleep(100);
    }
    return 0;
}
__attribute__((constructor)) static void start(void)
{
    const char *t = getenv("TAP"); struct ifreq r; pthread_t th;
    if (!t) return;
    memset(&r, 0, sizeof r); r.ifr_flags = IFF_TAP | IFF_NO_PI; strncpy(r.ifr_name, t, IFNAMSIZ - 1);
    fd = open("/dev/net/tun", O_RDWR | O_NONBLOCK);
    if (fd < 0 || ioctl(fd, TUNSETIFF, &r)) { perror("tap"); return; }
    nif.ip.a = htonl(0xC0A84D02); nif.output = out; dns.a = htonl(getenv("DNS") ? ntohl(inet_addr(getenv("DNS"))) : 0xC0A84D01);
    pcnet_lan = getenv("LAN") != 0;
    pthread_create(&th, 0, loop, 0);
}
