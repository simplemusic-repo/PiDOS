/* no network */
#ifndef PIDOS_INET_H
#define PIDOS_INET_H
#include <sys/socket.h>
#include <stdint.h>
struct in_addr { uint32_t s_addr; };
static inline int inet_pton(int af, const char *s, void *d) { (void) af; (void) s; (void) d; return 0; }
#endif
