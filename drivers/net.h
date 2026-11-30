#ifndef DRIVERS_NET_H
#define DRIVERS_NET_H

#include <stdint.h>
#include <stdbool.h>

#define NET_MAX_PACKET 1518

typedef struct {
    uint8_t mac[6];
    uint32_t ip;
    /* stats */
    uint64_t rx_total;
    uint64_t rx_arp;
    uint64_t rx_ip;
    uint64_t rx_icmp;
    uint64_t tx_total;
    uint64_t tx_dropped;
} netif_t;

bool net_init(void);
bool net_send(const uint8_t *pkt, uint16_t len);
void net_poll(void);
void net_arp_resolve(uint32_t ip, uint8_t mac_out[6]);
bool net_icmp_echo(uint32_t dst_ip);
netif_t *net_get_if(void);

#endif
