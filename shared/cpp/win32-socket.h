/*
 *   win32-socket.h
 *
 *   Winsock-compatible socket shim over POSIX sockets.
 *
 *   Extracted from win32-layer.{c,h} so the transport can be compiled and
 *   unit-tested on a plain POSIX host (no Android/JNI headers), and reused
 *   by other frontends (e.g. a WebAssembly build) that need the same
 */
#ifndef TRUNK_WIN32_SOCKET_H
#define TRUNK_WIN32_SOCKET_H

#ifndef FAR
#define FAR
#endif
#ifndef WORD
#define WORD unsigned short
#endif

#include <sys/types.h>
#include <sys/select.h>

typedef int SOCKET;
#define INVALID_SOCKET  (SOCKET)(~0)
#define SOCKET_ERROR            (-1)

#define WSAEINTR 10004L
#define WSAEWOULDBLOCK 10035L

/*
 * Winsock ioctl request encoding. win32/ws2tcpip.h defines FIONBIO for the
 * emulator core with exactly this formula, so both sides agree on the value
 * while the host <sys/ioctl.h> keeps its native (different) FIONBIO.
 */
// Prefixed names: glibc <sys/ioctl.h> redefines IOC_IN/IOCPARM_MASK with
// the Linux kernel semantics (IOC_IN = 0x40000000), which would silently
// change the value of the request code between translation units.
#define WINSOCK_IOCPARM_MASK    0x7f
#define WINSOCK_IOC_IN          0x80000000L
#define WINSOCK_IOW(x,y,t) (WINSOCK_IOC_IN|(((long)sizeof(t)&WINSOCK_IOCPARM_MASK)<<16)|((x)<<8)|(y))
#define WINSOCK_FIONBIO WINSOCK_IOW('f', 126, unsigned long)

typedef struct WSAData {
    WORD                    wVersion;
    WORD                    wHighVersion;
    //...
} WSADATA, * LPWSADATA;

extern int WSAGetLastError(void);
extern int WSAStartup(WORD wVersionRequested, LPWSADATA lpWSAData);
extern int WSACleanup(void);

extern int closesocket(SOCKET s);
int win32_select(int __fd_count, fd_set *__read_fds, fd_set *__write_fds, fd_set *__exception_fds,
                 struct timeval *__timeout);
// unsigned long instead of u_long: glibc does not define u_long in strict C99
extern int win32_ioctlsocket(SOCKET s, long cmd, unsigned long FAR *argp);

#endif //TRUNK_WIN32_SOCKET_H
