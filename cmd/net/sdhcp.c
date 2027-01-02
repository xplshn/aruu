/* sdhcp: simple DHCP client, ported from git.2f30.org/sdhcp */
/* see LICENSE file for copyright and license details */
#if FEATURE_NET_IOCTL
#include "source.h"
#endif

#include "arg.h"
#include "dhcpsock.h"
#include "net.h"
#include "timer.h"
#include "util.h"
#include "wexec.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "aruu_paths.h"

/* bootp packet layout: fields are byte arrays to avoid alignment/endian issues
 */
struct Bootp {
  unsigned char op[1];
  unsigned char htype[1];
  unsigned char hlen[1];
  unsigned char hops[1];
  unsigned char xid[4];
  unsigned char secs[2];
  unsigned char flags[2];
  unsigned char ciaddr[4];
  unsigned char yiaddr[4];
  unsigned char siaddr[4];
  unsigned char giaddr[4];
  unsigned char chaddr[16];
  unsigned char sname[64];
  unsigned char file[128];
  unsigned char magic[4];
  unsigned char optdata[312 - 4];
};

enum {
  DHCP_DISCOVER = 1,
  DHCP_OFFER,
  DHCP_REQUEST,
  DHCP_DECLINE,
  DHCP_ACK,
  DHCP_NAK,
  DHCP_RELEASE,
  DHCP_INFORM,
  /* internal sentinel values returned by dhcprecv */
  TIMEOUT0 = 200,
  TIMEOUT1,
  TIMEOUT2,

  BOOT_REQUEST = 1,
  BOOT_REPLY   = 2,
  /* bootp flags */
  F_BROADCAST = 1 << 15,

  /* bootp options */
  OB_PAD        = 0,
  OB_MASK       = 1,
  OB_ROUTER     = 3,
  OB_NAMESERVER = 5,
  OB_DNSSERVER  = 6,
  OB_HOSTNAME   = 12,
  OB_BADDR      = 28,
  /* dhcp-specific options */
  OD_IPADDR        = 50, /* 0x32 */
  OD_LEASE         = 51,
  OD_OVERLOAD      = 52,
  OD_TYPE          = 53, /* 0x35 */
  OD_SERVERID      = 54, /* 0x36 */
  OD_PARAMS        = 55, /* 0x37 */
  OD_MESSAGE       = 56,
  OD_MAXMSG        = 57,
  OD_RENEWALTIME   = 58,
  OD_REBINDINGTIME = 59,
  OD_VENDORCLASS   = 60,
  OD_CLIENTID      = 61, /* 0x3d */
  OD_TFTPSERVER    = 66,
  OD_BOOTFILE      = 67,
  OB_END           = 255,
};

enum { BROADCAST, UNICAST };

static struct Bootp  bp;
static unsigned char magic[] = {99, 130, 83, 99};

/* conf */
static unsigned char   xid[sizeof(bp.xid)];
static unsigned char   hwaddr[16];
static char            hostname[HOST_NAME_MAX + 1];
static time_t          starttime;
static char           *ifname = "eth0";
static unsigned char   cid[16];
static char           *program = "";
static struct DhcpSock sock;
/* negotiated lease values */
static unsigned char server[4];
static unsigned char client[4];
static unsigned char mask[4];
static unsigned char router[4];
static unsigned char dns[4];
/* the address of the lease is on the interface */
static int leased;

/* flags: default on=1, foreground=0 */
static int dflag = 1;
static int iflag = 1;
static int fflag = 0;

#define IP(a, b, c, d)                                                                             \
  (unsigned char[4])                                                                               \
  {                                                                                                \
    a, b, c, d                                                                                     \
  }

/* write src as n-byte big-endian into dst */
static void
hnput(unsigned char *dst, uint32_t src, size_t n)
{
  unsigned int i;

  for (i = 0; n--; i++)
    dst[i] = (src >> (n * 8)) & 0xff;
}

/* copy contents of src path into dfd; silently skips missing files */
static void
appendfile(int dfd, char *src)
{
  char buf[BUFSIZ];
  int  fd, n;

  if ((fd = open(src, O_RDONLY)) == -1)
    return;
  while ((n = read(fd, buf, sizeof(buf))) > 0)
    writeall(dfd, buf, n);
  close(fd);
}

static void
setdns(unsigned char ip[4])
{
  char buf[128];
  int  fd, n;

  if ((fd = creat(ARUU_PATH_RESOLV, 0644)) == -1) {
    weprintf("can't change /etc/resolv.conf:");
    return;
  }
  appendfile(fd, ARUU_PATH_RESOLV ".head");
  n = snprintf(buf, sizeof(buf), "\nnameserver %d.%d.%d.%d\n", ip[0], ip[1], ip[2], ip[3]);
  if (n > 0)
    writeall(fd, buf, n);
  appendfile(fd, ARUU_PATH_RESOLV ".tail");
  close(fd);
}

/* scan b's option data for opt; copy up to n bytes into data */
static void
optget(struct Bootp *b, void *data, int opt, int n)
{
  unsigned char *p   = b->optdata;
  unsigned char *top = ((unsigned char *)b) + sizeof(*b);
  int            code, len;

  while (p < top) {
    code = *p++;
    if (code == OB_PAD)
      continue;
    if (code == OB_END || p == top)
      break;
    len = *p++;
    if (len > top - p)
      break;
    if (code == opt) {
      memcpy(data, p, MIN(len, n));
      break;
    }
    p += len;
  }
}

/* append a raw-bytes option to p; return new write cursor */
static unsigned char *
optput(unsigned char *p, int opt, unsigned char *data, size_t len)
{
  *p++ = opt;
  *p++ = (unsigned char)len;
  memcpy(p, data, len);

  return p + len;
}

/* append a big-endian numeric option to p; return new write cursor */
static unsigned char *
hnoptput(unsigned char *p, int opt, uint32_t data, size_t len)
{
  *p++ = opt;
  *p++ = (unsigned char)len;
  hnput(p, data, len);

  return p + len;
}

static void
dhcpsend(int type, int how)
{
  unsigned char *ip, *p;

  memset(&bp, 0, sizeof(bp));
  hnput(bp.op, BOOT_REQUEST, 1);
  hnput(bp.htype, 1, 1);
  hnput(bp.hlen, 6, 1);
  memcpy(bp.xid, xid, sizeof(xid));
  hnput(bp.flags, F_BROADCAST, sizeof(bp.flags));
  hnput(bp.secs, time(NULL) - starttime, sizeof(bp.secs));
  memcpy(bp.magic, magic, sizeof(bp.magic));
  memcpy(bp.chaddr, hwaddr, sizeof(bp.chaddr));
  p = bp.optdata;
  p = hnoptput(p, OD_TYPE, type, 1);
  p = optput(p, OD_CLIENTID, cid, sizeof(cid));
  p = optput(p, OB_HOSTNAME, (unsigned char *)hostname, strlen(hostname));

  switch (type) {
    case DHCP_DISCOVER:
      break;
    case DHCP_REQUEST:
      p = optput(p, OD_IPADDR, client, sizeof(client));
      p = optput(p, OD_SERVERID, server, sizeof(server));
      break;
    case DHCP_RELEASE:
      memcpy(bp.ciaddr, client, sizeof(client));
      p = optput(p, OD_IPADDR, client, sizeof(client));
      p = optput(p, OD_SERVERID, server, sizeof(server));
      break;
  }
  *p++ = OB_END;

  ip = (how == BROADCAST) ? IP(255, 255, 255, 255) : server;
  if (dhcp_send(&sock, ip, &bp, p - (unsigned char *)&bp) < 0)
    eprintf("send:");
}

/* block until a message or a timer; return DHCP message type or a
 * TIMEOUT* sentinel */
static int
dhcprecv(void)
{
  unsigned char type = 0;
  int           fired;

  if ((fired = timer_wait(sock.fd)) == -1)
    eprintf("poll:");
  if (!fired) {
    memset(&bp, 0, sizeof(bp));
    if (dhcp_recv(&sock, &bp, sizeof(bp)) < 0)
      eprintf("receive:");
    optget(&bp, &type, OD_TYPE, sizeof(type));
    return type;
  }
  if (fired & 1)
    type = TIMEOUT0;
  if (fired & 2)
    type = TIMEOUT1;
  if (fired & 4)
    type = TIMEOUT2;
  return type;
}

static void
acceptlease(void)
{
  char buf[128];

  if (iflag) {
    if (net_set_lease(ifname, client, mask, router) < 0)
      eprintf("can't set ip, socket:");
    leased = 1;
  }
  if (dflag)
    setdns(dns);
  if (*program) {
    snprintf(buf, sizeof(buf), "%d.%d.%d.%d", server[0], server[1], server[2], server[3]);
    setenv("SERVER", buf, 1);
    snprintf(buf, sizeof(buf), "%d.%d.%d.%d", client[0], client[1], client[2], client[3]);
    setenv("CLIENT", buf, 1);
    snprintf(buf, sizeof(buf), "%d.%d.%d.%d", mask[0], mask[1], mask[2], mask[3]);
    setenv("MASK", buf, 1);
    snprintf(buf, sizeof(buf), "%d.%d.%d.%d", router[0], router[1], router[2], router[3]);
    setenv("ROUTER", buf, 1);
    snprintf(buf, sizeof(buf), "%d.%d.%d.%d", dns[0], dns[1], dns[2], dns[3]);
    setenv("DNS", buf, 1);
    wsystem(program);
  }
}

/* a lease that ended leaves nothing of its on the interface */
static void
droplease(void)
{
  if (!leased)
    return;
  leased = 0;
  if (net_drop_lease(ifname, client, mask, router) < 0)
    weprintf("%s: the address of the lease stays:", ifname);
}

static void
settimeout(int n, const struct timespec *ts)
{
  if (timer_set(n, ts) < 0)
    eprintf("timer_set:");
}

/* set ts to expire halfway to the remaining time on timer n, minimum 60s */
static void
calctimeout(int n, struct timespec *ts)
{
  if (timer_left(n, ts) < 0)
    eprintf("timer_left:");
  ts->tv_nsec /= 2;
  if (ts->tv_sec % 2)
    ts->tv_nsec += 500000000;
  ts->tv_sec /= 2;
  if (ts->tv_sec < 60) {
    ts->tv_sec  = 60;
    ts->tv_nsec = 0;
  }
}

/* RFC 2131 DHCP state machine */
static void
run(void)
{
  int             forked = 0, t;
  pid_t           pid;
  struct timespec timeout = {0};
  uint32_t        renewaltime, rebindingtime, lease;

Init:
  droplease();
  dhcpsend(DHCP_DISCOVER, BROADCAST);
  timeout.tv_sec  = 1;
  timeout.tv_nsec = 0;
  settimeout(0, &timeout);
  goto Selecting;
Selecting:
  for (;;) {
    switch (dhcprecv()) {
      case DHCP_OFFER:
        memcpy(client, bp.yiaddr, sizeof(client));
        optget(&bp, server, OD_SERVERID, sizeof(server));
        goto Requesting;
      case TIMEOUT0:
        goto Init;
    }
  }
Requesting:
  for (t = 4; t <= 64; t *= 2) {
    dhcpsend(DHCP_REQUEST, BROADCAST);
    timeout.tv_sec = t;
    settimeout(0, &timeout);
    for (;;) {
      switch (dhcprecv()) {
        case DHCP_ACK:
          goto Bound;
        case DHCP_NAK:
          goto Init;
        case TIMEOUT0:
          break;
        default:
          continue;
      }
      break;
    }
  }
  /* no ACK after several DHCPREQUEST attempts */
  goto Init;
Bound:
  optget(&bp, mask, OB_MASK, sizeof(mask));
  optget(&bp, router, OB_ROUTER, sizeof(router));
  optget(&bp, dns, OB_DNSSERVER, sizeof(dns));
  optget(&bp, &renewaltime, OD_RENEWALTIME, sizeof(renewaltime));
  optget(&bp, &rebindingtime, OD_REBINDINGTIME, sizeof(rebindingtime));
  optget(&bp, &lease, OD_LEASE, sizeof(lease));
  renewaltime   = ntohl(renewaltime);
  rebindingtime = ntohl(rebindingtime);
  lease         = ntohl(lease);
  acceptlease();
  puts("Bound. Network configured.");
  if (!fflag && !forked) {
    pid = fork();
    if (pid < 0)
      eprintf("fork:");
    if (pid > 0)
      exit(0);
    forked = 1;
  }
  timeout.tv_sec = renewaltime;
  settimeout(0, &timeout);
  timeout.tv_sec = rebindingtime;
  settimeout(1, &timeout);
  timeout.tv_sec = lease;
  settimeout(2, &timeout);
  for (;;) {
    switch (dhcprecv()) {
      case TIMEOUT0: /* t1: enter renewing */
        goto Renewing;
      case TIMEOUT1: /* t2: enter rebinding */
        goto Rebinding;
      case TIMEOUT2: /* lease expired */
        goto Init;
    }
  }
Renewing:
  dhcpsend(DHCP_REQUEST, UNICAST);
  calctimeout(1, &timeout);
  settimeout(0, &timeout);
  for (;;) {
    switch (dhcprecv()) {
      case DHCP_ACK:
        goto Bound;
      case TIMEOUT0: /* resend unicast */
        goto Renewing;
      case TIMEOUT1: /* t2 elapsed */
        goto Rebinding;
      case TIMEOUT2:
      case DHCP_NAK:
        goto Init;
    }
  }
Rebinding:
  calctimeout(2, &timeout);
  settimeout(0, &timeout);
  dhcpsend(DHCP_REQUEST, BROADCAST);
  for (;;) {
    switch (dhcprecv()) {
      case DHCP_ACK:
        goto Bound;
      case TIMEOUT0: /* resend broadcast */
        goto Rebinding;
      case TIMEOUT2: /* lease expired */
      case DHCP_NAK:
        goto Init;
    }
  }
}

static void
cleanexit(int unused)
{
  (void)unused;
  dhcpsend(DHCP_RELEASE, UNICAST);
  droplease();
  _exit(0);
}

static void
usage(void)
{
  eprintf("usage: %s [-d] [-e program] [-f] [-i] [ifname] [clientid]\n", argv0);
}

// ?man sdhcp: minimal DHCP client
// ?man arguments: [ifname] [clientid]
// ?man Obtain an IPv4 lease via DHCP on the given interface.
int
main(int argc, char *argv[])
{
  int rnd;

  ARGBEGIN
  {
    // ?man -d: Leave /etc/resolv.conf as it is.
    case 'd':
      dflag = 0;
      break;
    // ?man -e program: Run program on each lease, with SERVER, CLIENT, MASK, ROUTER and DNS in its environment.
    case 'e':
      program = EARGF(usage());
      break;
    // ?man -f: Stay in the foreground.
    case 'f':
      fflag = 1;
      break;
    // ?man -i: Do not put the address on the interface.
    case 'i':
      iflag = 0;
      break;
    default:
      usage();
      break;
  }
  ARGEND

  if (argc)
    ifname = argv[0];
  if (argc >= 2)
    strlcpy((char *)cid, argv[1], sizeof(cid));

  signal(SIGTERM, cleanexit);

  if (gethostname(hostname, sizeof(hostname)) == -1)
    eprintf("gethostname:");

  if (dhcp_open(&sock, ifname) < 0)
    eprintf("%s:", ifname);
  if (net_get_hwaddr(sock.fd, ifname, hwaddr, sizeof(hwaddr)) < 0)
    eprintf("%s: no hardware address:", ifname);
  if (!cid[0])
    memcpy(cid, hwaddr, sizeof(cid));

  if ((rnd = open(ARUU_PATH_DEVURANDOM, O_RDONLY)) == -1)
    eprintf("open /dev/urandom:");
  if (read(rnd, xid, sizeof(xid)) != (ssize_t)sizeof(xid))
    eprintf("read /dev/urandom:");
  close(rnd);

  if (timer_init(3) == -1)
    eprintf("timer_init:");

  starttime = time(NULL);
  run();

  return 0;
}
