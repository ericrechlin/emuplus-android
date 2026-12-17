#ifndef TRUNK_WS2TCPIP_H
#define TRUNK_WS2TCPIP_H

#include <sys/endian.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <unistd.h>
#include <linux/in.h>
#include <linux/in6.h>
#include <linux/tcp.h>
#include <netinet/in6.h>
#include <sys/select.h>

typedef struct sockaddr_in6 SOCKADDR_IN6_LH;
typedef SOCKADDR_IN6_LH *PSOCKADDR_IN6;
typedef struct in6_addr *PIN6_ADDR;


/* FIONBIO must stay identical to WINSOCK_FIONBIO in win32-socket.h (the
   value win32_ioctlsocket() accepts); literal formula without the IOC_IN
   name because glibc <sys/ioctl.h> redefines it with kernel semantics. */
#define FIONBIO     (0x80000000L|(((long)sizeof(u_long)&0x7f)<<16)|(('f')<<8)|(126)) /* set/clear non-blocking i/o */

typedef struct timeval TIMEVAL;
typedef fd_set FD_SET;

//#define closesocket close
#define select win32_select
#define ioctlsocket win32_ioctlsocket


#endif //TRUNK_WS2TCPIP_H
