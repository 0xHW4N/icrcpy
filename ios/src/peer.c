#include "peer.h"

#include <arpa/inet.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/sysctl.h>

#include "log.h"
#include "pcblist.h"

bool peer_is_usb(int fd) {
  static const char kList[] = "net.inet.tcp.pcblist_n";
  struct sockaddr_in peer, me;
  socklen_t peer_size = sizeof peer, me_size = sizeof me;
  size_t size = 0;
  if (getpeername(fd, (struct sockaddr *)&peer, &peer_size) || getsockname(fd, (struct sockaddr *)&me, &me_size) ||
      sysctlbyname(kList, NULL, &size, NULL, 0)) {
    LOG("connection refused: cannot look up the other end (%s)", strerror(errno));
    return false;
  }
  size += 65536;  // connections opened since we asked for the size
  uint8_t *list = malloc(size);
  const bool usb = list && !sysctlbyname(kList, list, &size, NULL, 0) &&
                   pcblist_peer_is_kernel(list, size, ntohs(peer.sin_port), ntohs(me.sin_port));
  free(list);
  static int refused;  // another program could try for ever; the log must not grow with it
  if (!usb && refused++ < 20) LOG("connection refused: port %d is not a USB connection", ntohs(peer.sin_port));
  return usb;
}