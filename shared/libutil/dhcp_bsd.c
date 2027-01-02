/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../dhcpsock.h"
#include "../net.h"
#include "../util.h"

/* the BSDs send nothing from an interface without an address, so frames are written and read whole
 * through bpf, and only a server the routes reach is spoken to over udp */
#include <sys/param.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/time.h>

#include <net/bpf.h>
#include <net/ethernet.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <netinet/udp.h>

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include "aruu_paths.h"

#define HEADERS   (sizeof(struct ether_header) + sizeof(struct ip) + sizeof(struct udphdr))
#define FRAME_MAX (ETHER_MAX_LEN - ETHER_CRC_LEN)

static unsigned char mac[ETHER_ADDR_LEN];

static uint16_t
checksum(const void *p, size_t n)
{
  const unsigned char *b   = p;
  uint32_t             sum = 0;
  size_t               i;

  for (i = 0; i + 1 < n; i += 2)
    sum += (uint32_t)b[i] << 8 | b[i + 1];
  while (sum >> 16)
    sum = (sum & 0xffff) + (sum >> 16);
  return htons((uint16_t)~sum);
}

/* only what is addressed to a dhcp client: ipv4, udp, a whole datagram, the client port */
static int
filter(int fd)
{
  struct bpf_insn insn[] = {
      BPF_STMT(BPF_LD + BPF_H + BPF_ABS, 12),
      BPF_JUMP(BPF_JMP + BPF_JEQ + BPF_K, ETHERTYPE_IP, 0, 8),
      BPF_STMT(BPF_LD + BPF_B + BPF_ABS, 23),
      BPF_JUMP(BPF_JMP + BPF_JEQ + BPF_K, IPPROTO_UDP, 0, 6),
      BPF_STMT(BPF_LD + BPF_H + BPF_ABS, 20),
      BPF_JUMP(BPF_JMP + BPF_JSET + BPF_K, IP_OFFMASK, 4, 0),
      BPF_STMT(BPF_LDX + BPF_B + BPF_MSH, 14),
      BPF_STMT(BPF_LD + BPF_H + BPF_IND, 16),
      BPF_JUMP(BPF_JMP + BPF_JEQ + BPF_K, DHCP_CLIENT_PORT, 0, 1),
      BPF_STMT(BPF_RET + BPF_K, (u_int)-1),
      BPF_STMT(BPF_RET + BPF_K, 0),
  };
  struct bpf_program program = {sizeof(insn) / sizeof(insn[0]), insn};

  return ioctl(fd, BIOCSETF, &program);
}

int
dhcp_open(struct DhcpSock *s, const char *ifname)
{
  struct ifreq ifr;
  u_int        on = 1;
  int          fd, udp;

  s->fd = s->udp = -1;
  if (net_get_hwaddr(-1, ifname, mac, sizeof(mac)) < 0)
    return -1;
  if ((fd = open(ARUU_PATH_DEVBPF, O_RDWR)) < 0)
    return -1;
  memset(&ifr, 0, sizeof(ifr));
  strlcpy(ifr.ifr_name, ifname, sizeof(ifr.ifr_name));
  if (ioctl(fd, BIOCSETIF, &ifr) < 0 || ioctl(fd, BIOCIMMEDIATE, &on) < 0 || filter(fd) < 0
      || (udp = socket(AF_INET, SOCK_DGRAM, 0)) < 0) {
    close(fd);
    return -1;
  }
  s->fd  = fd;
  s->udp = udp;
  return 0;
}

int
dhcp_send(struct DhcpSock *s, const unsigned char dst[4], const void *data, size_t n)
{
  static const unsigned char everyone[4] = {255, 255, 255, 255};
  unsigned char              frame[FRAME_MAX];
  struct ether_header        eh;
  struct ip                  ip;
  struct udphdr              udp;
  struct sockaddr_in         a;

  if (memcmp(dst, everyone, 4) != 0) {
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port   = htons(DHCP_SERVER_PORT);
    memcpy(&a.sin_addr, dst, 4);
    return sendto(s->udp, data, n, 0, (struct sockaddr *)&a, sizeof(a)) < 0 ? -1 : 0;
  }
  if (n > sizeof(frame) - HEADERS) {
    errno = EMSGSIZE;
    return -1;
  }
  memset(eh.ether_dhost, 0xff, sizeof(eh.ether_dhost));
  memcpy(eh.ether_shost, mac, sizeof(eh.ether_shost));
  eh.ether_type = htons(ETHERTYPE_IP);

  memset(&ip, 0, sizeof(ip));
  ip.ip_v   = IPVERSION;
  ip.ip_hl  = sizeof(ip) / 4;
  ip.ip_len = htons((uint16_t)(sizeof(ip) + sizeof(udp) + n));
  ip.ip_ttl = IPDEFTTL;
  ip.ip_p   = IPPROTO_UDP;
  memcpy(&ip.ip_dst, dst, 4);
  ip.ip_sum = checksum(&ip, sizeof(ip));

  /* ipv4 lets a udp checksum be absent */
  memset(&udp, 0, sizeof(udp));
  udp.uh_sport = htons(DHCP_CLIENT_PORT);
  udp.uh_dport = htons(DHCP_SERVER_PORT);
  udp.uh_ulen  = htons((uint16_t)(sizeof(udp) + n));

  memcpy(frame, &eh, sizeof(eh));
  memcpy(frame + sizeof(eh), &ip, sizeof(ip));
  memcpy(frame + sizeof(eh) + sizeof(ip), &udp, sizeof(udp));
  memcpy(frame + HEADERS, data, n);
  return write(s->fd, frame, HEADERS + n) < 0 ? -1 : 0;
}

ssize_t
dhcp_recv(struct DhcpSock *s, void *data, size_t n)
{
  static unsigned char *buf;
  static u_int          size;
  struct bpf_hdr        h;
  unsigned char        *p;
  ssize_t               got;
  size_t                at, len;

  if (!buf) {
    if (ioctl(s->fd, BIOCGBLEN, &size) < 0)
      return -1;
    buf = emalloc(size);
  }
  /* a read hands over every frame that waits, each behind a header of bpf's */
  if ((got = read(s->fd, buf, size)) < 0)
    return -1;
  for (at = 0; at + sizeof(h) <= (size_t)got; at += BPF_WORDALIGN(h.bh_hdrlen + h.bh_caplen)) {
    memcpy(&h, buf + at, sizeof(h));
    p = buf + at + h.bh_hdrlen;
    if (h.bh_caplen < HEADERS)
      continue;
    /* the filter saw to the protocols: skip the ip header by its own length */
    len = sizeof(struct ether_header) + (size_t)(p[sizeof(struct ether_header)] & 0x0f) * 4
          + sizeof(struct udphdr);
    if (h.bh_caplen < len)
      continue;
    p += len;
    len = MIN(n, h.bh_caplen - len);
    memcpy(data, p, len);
    return (ssize_t)len;
  }
  return 0;
}
