#include "net.h"
#include "kernel.h"
#include "string.h"
#include "serial.h"
#include "cpu.h"
#include "vmm.h"
#include "pmm.h"

/* ---------------- PCI config ---------------- */

#define PCI_CONFIG_ADDR 0xCF8
#define PCI_CONFIG_DATA 0xCFC

static uint32_t pci_read32(uint8_t bus, uint8_t dev, uint8_t fn, uint8_t reg) {
    uint32_t addr = 0x80000000u | ((uint32_t)bus << 16) |
                    ((uint32_t)dev << 11) | ((uint32_t)fn << 8) |
                    (reg & 0xFC);
    outl(PCI_CONFIG_ADDR, addr);
    return inl(PCI_CONFIG_DATA);
}

/* ---------------- e1000 registers (BAR0 offsets) ---------------- */

#define E1000_CTRL   0x0000
#define E1000_STATUS  0x0008
#define E1000_ICR    0x00C0
#define E1000_IMS    0x00D0
#define E1000_RCTL   0x0100
#define E1000_TCTL   0x0400
#define E1000_RDBAL  0x2800
#define E1000_RDBAH  0x2804
#define E1000_RDLEN  0x2808
#define E1000_RDH    0x2810
#define E1000_RDT    0x2818
#define E1000_TDBAL  0x3800
#define E1000_TDBAH  0x3804
#define E1000_TDLEN  0x3808
#define E1000_TDH    0x3810
#define E1000_TDT    0x3818
#define E1000_RAL    0x5400
#define E1000_RAH    0x5404

#define RCTL_EN      0x00000002
#define RCTL_SBP     0x00000004
#define RCTL_UPE     0x00000008
#define RCTL_MPE     0x00000010
#define RCTL_LPE     0x00000020
#define RCTL_BAM     0x00008000
#define RCTL_BSIZE_2048 0x00020000
#define RCTL_SECRC    0x04000000
#define TCTL_EN      0x00000002
#define TCTL_PSP     0x00000008
#define TCTL_CT_SHIFT 4
#define TCTL_COLD_SHIFT 12

#define RX_DESC_COUNT 32
#define TX_DESC_COUNT 32
#define RX_BUF_SIZE   2048

typedef struct {
    uint64_t addr;
    uint16_t length;
    uint16_t checksum;
    uint8_t status;
    uint8_t errors;
    uint16_t special;
} __attribute__((packed)) e1000_rx_desc_t;

typedef struct {
    uint64_t addr;
    uint16_t length;
    uint8_t cso;
    uint8_t cmd;
    uint8_t status;
    uint8_t css;
    uint16_t special;
} __attribute__((packed)) e1000_tx_desc_t;

/* ---------------- driver state ---------------- */

static volatile uint32_t *mmio = NULL;
static uint16_t io_base = 0;
static uint8_t rx_buffers[RX_DESC_COUNT][RX_BUF_SIZE] __attribute__((aligned(16)));
static uint8_t tx_buffers[TX_DESC_COUNT][RX_BUF_SIZE] __attribute__((aligned(16)));
static e1000_rx_desc_t rx_descs[RX_DESC_COUNT] __attribute__((aligned(16)));
static e1000_tx_desc_t tx_descs[TX_DESC_COUNT] __attribute__((aligned(16)));

static uint32_t rx_cur = 0;
static uint32_t tx_cur = 0;
static uint32_t tx_head = 0;

/* static kernel arrays live at KERNEL_VMA_BASE; DMA needs physical */
#define KPHYS(ptr) ((uint64_t)(ptr) - KERNEL_VMA_BASE)

static netif_t nif;
static bool net_up = false;

static inline uint32_t reg_read(uint32_t off) {
    if (mmio) return mmio[off / 4];
    return inl(io_base + off);
}
static inline void reg_write(uint32_t off, uint32_t val) {
    if (mmio) mmio[off / 4] = val;
    else outl(io_base + off, val);
}

/* ---------------- IP helpers ---------------- */

static uint16_t checksum16(const uint8_t *data, uint32_t len) {
    uint32_t sum = 0;
    for (uint32_t i = 0; i + 1 < len; i += 2) {
        sum += ((uint16_t)data[i] << 8) | data[i + 1];
    }
    if (len & 1) sum += (uint16_t)data[len - 1] << 8;
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (uint16_t)~sum;
}

static uint32_t ip_parse(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

static void eth_broadcast(uint8_t mac[6]) {
    memset(mac, 0xFF, 6);
}

/* ---------------- e1000 driver ---------------- */

static void e1000_write_mac(void) {
    uint32_t low = (uint32_t)nif.mac[0] | ((uint32_t)nif.mac[1] << 8) |
                   ((uint32_t)nif.mac[2] << 16) | ((uint32_t)nif.mac[3] << 24);
    uint32_t high = (uint32_t)nif.mac[4] | ((uint32_t)nif.mac[5] << 8);
    reg_write(E1000_RAL, low);
    reg_write(E1000_RAH, high | 0x80000000); /* AV: address valid */
}

static void e1000_rx_init(void) {
    for (int i = 0; i < RX_DESC_COUNT; i++) {
        memset(&rx_descs[i], 0, sizeof(rx_descs[i]));
        rx_descs[i].addr = KPHYS(rx_buffers[i]);
    }
    reg_write(E1000_RDBAL, (uint32_t)KPHYS(rx_descs));
    reg_write(E1000_RDBAH, (uint32_t)(KPHYS(rx_descs) >> 32));
    reg_write(E1000_RDLEN, sizeof(rx_descs));
    reg_write(E1000_RDH, 0);
    reg_write(E1000_RDT, RX_DESC_COUNT - 1);
    reg_write(E1000_RCTL, RCTL_EN | RCTL_SBP | RCTL_UPE | RCTL_MPE |
                           RCTL_LPE | RCTL_BAM | RCTL_BSIZE_2048 | RCTL_SECRC);
}

static void e1000_tx_init(void) {
    for (int i = 0; i < TX_DESC_COUNT; i++) {
        memset(&tx_descs[i], 0, sizeof(tx_descs[i]));
        tx_descs[i].addr = KPHYS(tx_buffers[i]);
    }
    reg_write(E1000_TDBAL, (uint32_t)KPHYS(tx_descs));
    reg_write(E1000_TDBAH, (uint32_t)(KPHYS(tx_descs) >> 32));
    reg_write(E1000_TDLEN, sizeof(tx_descs));
    reg_write(E1000_TDH, 0);
    reg_write(E1000_TDT, 0);
    reg_write(E1000_TCTL, TCTL_EN | TCTL_PSP |
                           (0x10 << TCTL_CT_SHIFT) |
                           (0x40 << TCTL_COLD_SHIFT));
}

bool net_init(void) {
    /* find NIC: PCI class 0x02, vendor 0x8086 (Intel) */
    int found = -1;
    for (int dev = 0; dev < 32 && found < 0; dev++) {
        uint32_t hdr = pci_read32(0, dev, 0, 0);
        if ((hdr & 0xFFFF) == 0xFFFF) continue;
        uint32_t classrev = pci_read32(0, dev, 0, 0x08);
        if (((classrev >> 16) & 0xFFFF) == 0x0200) found = dev;
    }
    if (found < 0) {
        serial_printf("[net] no e1000 found\n");
        return false;
    }

    uint32_t bar0 = pci_read32(0, found, 0, 0x10);
    bool io_bar = (bar0 & 1) != 0;

    /* enable memory space + bus mastering */
    uint32_t cmd = pci_read32(0, found, 0, 0x04);
    outl(PCI_CONFIG_ADDR, 0x80000000u | ((uint32_t)found << 11) | 0x04);
    outl(PCI_CONFIG_DATA, cmd | 0x6);

    if (!io_bar) {
        /* memory-mapped BAR */
        uint64_t phys = bar0 & 0xFFFFFFF0ULL;
        uint64_t virt = MMIO_VMA_BASE + 0x100000;
        for (uint64_t off = 0; off < 0x4000; off += 4096) {
            if (vmm_map_page(virt + off, phys + off, PAGE_WRITABLE | PAGE_NX) != 0) {
                serial_printf("[net] mmio map failed\n");
                return false;
            }
        }
        mmio = (volatile uint32_t *)virt;
    } else {
        /* I/O BAR */
        io_base = bar0 & 0xFFFC;
    }

    /* derive MAC from RAL/RAH (eeprom already loaded by firmware) */
    uint32_t l = reg_read(E1000_RAL);
    uint32_t h = reg_read(E1000_RAH);
    nif.mac[0] = l & 0xFF;
    nif.mac[1] = (l >> 8) & 0xFF;
    nif.mac[2] = (l >> 16) & 0xFF;
    nif.mac[3] = (l >> 24) & 0xFF;
    nif.mac[4] = h & 0xFF;
    nif.mac[5] = (h >> 8) & 0xFF;
    nif.ip = 0x0A00020F; /* 10.0.2.15 (QEMU user net) */

    e1000_write_mac();
    e1000_rx_init();
    e1000_tx_init();

    net_up = true;
    serial_printf("[net] e1000 %02x:%02x:%02x:%02x:%02x:%02x via %s ip=10.0.2.15\n",
                  nif.mac[0], nif.mac[1], nif.mac[2],
                  nif.mac[3], nif.mac[4], nif.mac[5],
                  mmio ? "mmio" : "io");
    return true;
}

bool net_send(const uint8_t *pkt, uint16_t len) {
    if (!net_up || len > RX_BUF_SIZE) return false;
    uint32_t desc = tx_cur;
    /* wait for descriptor to be consumed */
    int tries = 1000000;
    while (tries-- && (tx_descs[desc].status & 0x0F)) cpu_pause();
    if (tries <= 0) {
        nif.tx_dropped++;
        return false;
    }
    memcpy(tx_buffers[desc], pkt, len);
    tx_descs[desc].length = len;
    tx_descs[desc].cmd = 0x0B; /* EOP | IFCS | RS */
    tx_descs[desc].status = 0;
    tx_cur = (tx_cur + 1) % TX_DESC_COUNT;
    reg_write(E1000_TDT, tx_cur);
    nif.tx_total++;
    return true;
}

static bool eth_dst_is_me(const uint8_t *mac) {
    for (int i = 0; i < 6; i++) if (mac[i] != nif.mac[i]) return false;
    return true;
}

static void handle_arp(const uint8_t *pkt) {
    nif.rx_arp++;
    const uint8_t *arp = pkt + 14;
    uint16_t op = ((uint16_t)arp[6] << 8) | arp[7];
    if (op != 1) return; /* request only */
    uint32_t tip = ip_parse(arp + 24);
    if (tip != nif.ip) return;

    /* build ethernet + arp reply */
    uint8_t out[42];
    memset(out, 0, sizeof(out));
    memcpy(out, arp + 8, 6);          /* dst = sender mac */
    memcpy(out + 6, nif.mac, 6);      /* src = our mac */
    out[12] = 0x08; out[13] = 0x06;  /* ARP */
    out[14] = 0; out[15] = 1;         /* htype */
    out[16] = 0x08; out[17] = 0x00;   /* ptype */
    out[18] = 6; out[19] = 4;         /* hlen/plen */
    out[20] = 0; out[21] = 2;         /* reply */
    memcpy(out + 22, nif.mac, 6);
    out[28] = (nif.ip >> 24) & 0xFF; out[29] = (nif.ip >> 16) & 0xFF;
    out[30] = (nif.ip >> 8) & 0xFF; out[31] = nif.ip & 0xFF;
    memcpy(out + 32, arp + 8, 6);
    memcpy(out + 38, arp + 14, 4);
    net_send(out, 42);
}

static void handle_icmp(const uint8_t *pkt, uint16_t len) {
    nif.rx_icmp++;
    const uint8_t *ip = pkt + 14;
    uint8_t ihl = (ip[0] & 0x0F) * 4;
    uint8_t proto = ip[9];
    if (proto != 1) return; /* ICMP */
    if (len - 14 - ihl < 8) return;
    const uint8_t *icmp = ip + ihl;
    if (icmp[0] != 8) return; /* echo request */

    uint8_t out[512];
    uint16_t total = len;
    if (total > sizeof(out)) total = sizeof(out);
    memcpy(out, pkt, total);
    /* ethernet: dst = original sender, src = us (already) */
    memcpy(out, pkt + 6, 6);
    /* ip: src = original dst, dst = original src */
    memcpy(out + 14 + 12, pkt + 14 + 16, 4);
    memcpy(out + 14 + 16, pkt + 14 + 12, 4);
    uint8_t *oicmp = out + 14 + ihl;
    oicmp[0] = 0;             /* echo reply */
    oicmp[1] = 0;
    uint16_t icmp_len = total - 14 - ihl;
    uint16_t cs = checksum16(oicmp, icmp_len);
    oicmp[2] = (cs >> 8) & 0xFF;
    oicmp[3] = cs & 0xFF;
    uint8_t *oip = out + 14;
    oip[10] = 0; oip[11] = 0;
    cs = checksum16(oip, ihl);
    oip[10] = (cs >> 8) & 0xFF;
    oip[11] = cs & 0xFF;
    net_send(out, total);
}

static void handle_ipv4(const uint8_t *pkt, uint16_t len) {
    nif.rx_ip++;
    const uint8_t *ip = pkt + 14;
    /* dst ip check (own) */
    if (ip_parse(ip + 16) != nif.ip) return;
    handle_icmp(pkt, len);
}

void net_poll(void) {
    if (!net_up) return;
    while ((rx_descs[rx_cur].status & 0x01) == 0) {
        uint16_t len = rx_descs[rx_cur].length;
        const uint8_t *pkt = rx_buffers[rx_cur];
        nif.rx_total++;
        if (len >= 14) {
            uint16_t ethertype = ((uint16_t)pkt[12] << 8) | pkt[13];
            if (ethertype == 0x0806) handle_arp(pkt);
            else if (ethertype == 0x0800) handle_ipv4(pkt, len);
            else if (ethertype == 0x0608) { /* QEMU RARP: ignore */ }
        }
        rx_descs[rx_cur].status = 0;
        rx_cur = (rx_cur + 1) % RX_DESC_COUNT;
        reg_write(E1000_RDT, rx_cur > 0 ? rx_cur - 1 : RX_DESC_COUNT - 1);
        /* limit work per poll */
        if (nif.rx_total > 4096) break;
    }
}

void net_arp_resolve(uint32_t ip, uint8_t mac_out[6]) {
    memset(mac_out, 0, 6);
    if (!net_up) return;
    uint8_t pkt[42];
    memset(pkt, 0, sizeof(pkt));
    eth_broadcast(pkt);
    memcpy(pkt + 6, nif.mac, 6);
    pkt[12] = 0x08; pkt[13] = 0x06;
    pkt[15] = 1; pkt[17] = 0x08;
    pkt[18] = 6; pkt[19] = 4;
    pkt[21] = 1;
    memcpy(pkt + 22, nif.mac, 6);
    pkt[28] = (nif.ip >> 24) & 0xFF; pkt[29] = (nif.ip >> 16) & 0xFF;
    pkt[30] = (nif.ip >> 8) & 0xFF; pkt[31] = nif.ip & 0xFF;
    memset(pkt + 32, 0, 6);
    pkt[38] = (ip >> 24) & 0xFF; pkt[39] = (ip >> 16) & 0xFF;
    pkt[40] = (ip >> 8) & 0xFF; pkt[41] = ip & 0xFF;
    net_send(pkt, 42);
    /* poll briefly for reply */
    for (int i = 0; i < 2000 && mac_out[0] == 0; i++) {
        net_poll();
        cpu_pause();
    }
}

bool net_icmp_echo(uint32_t dst_ip) {
    if (!net_up) return false;
    uint8_t pkt[70];
    memset(pkt, 0, sizeof(pkt));
    memcpy(pkt, nif.mac, 6);        /* dst reported placeholder; real dst below */
    /* we send to default gateway after ARP; for simplicity use broadcast route
     * via ARP-resolved gw mac if cached, else broadcast */
    uint8_t dst_mac[6];
    net_arp_resolve(dst_ip, dst_mac);
    if (dst_mac[0] == 0) eth_broadcast(dst_mac);
    memcpy(pkt, dst_mac, 6);
    memcpy(pkt + 6, nif.mac, 6);
    pkt[12] = 0x08; pkt[13] = 0x00;
    /* IPv4 header */
    pkt[14] = 0x45;
    uint16_t total = 20 + 8 + 32;
    pkt[16] = (total >> 8) & 0xFF; pkt[17] = total & 0xFF;
    pkt[18] = 0; pkt[19] = 1;      /* id */
    pkt[20] = 0; pkt[21] = 0;      /* flags/frag */
    pkt[22] = 64;                   /* ttl */
    pkt[23] = 1;                    /* icmp */
    pkt[26] = (nif.ip >> 24) & 0xFF; pkt[27] = (nif.ip >> 16) & 0xFF;
    pkt[28] = (nif.ip >> 8) & 0xFF; pkt[29] = nif.ip & 0xFF;
    pkt[30] = (dst_ip >> 24) & 0xFF; pkt[31] = (dst_ip >> 16) & 0xFF;
    pkt[32] = (dst_ip >> 8) & 0xFF; pkt[33] = dst_ip & 0xFF;
    /* icmp echo */
    pkt[34] = 8; pkt[35] = 0;      /* type/code */
    pkt[36] = 0; pkt[37] = 0;      /* checksum */
    pkt[38] = 0; pkt[39] = 0;      /* id */
    pkt[40] = 0; pkt[41] = 0;      /* seq */
    for (int i = 0; i < 32; i++) pkt[42 + i] = 'A' + (i % 26);
    uint16_t cs = checksum16(pkt + 34, 40);
    pkt[36] = (cs >> 8) & 0xFF; pkt[37] = cs & 0xFF;
    cs = checksum16(pkt + 14, 20);
    pkt[24] = (cs >> 8) & 0xFF; pkt[25] = cs & 0xFF;
    return net_send(pkt, total);
}

netif_t *net_get_if(void) { return &nif; }
