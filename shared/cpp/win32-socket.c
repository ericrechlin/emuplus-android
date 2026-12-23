/*
 *   win32-socket.c
 *
 *   Winsock-compatible socket shim over POSIX sockets. Deliberately free of
 *   Android/JNI includes so it can be compiled and tested on a POSIX host.
 *
 *   Contract notes (winsock semantics the HP-IL transport in core/tcpip.c
 *   relies on):
 *   - ioctlsocket(s, FIONBIO, &flag) must really toggle O_NONBLOCK, the
 *     non-blocking connect path of TcpSendFrame() depends on it;
 *   - a non-blocking connect() that cannot complete immediately reports
 *     EINPROGRESS on POSIX but WSAEWOULDBLOCK on Winsock, so WSAGetLastError()
 *     maps errno accordingly;
 *   - select() with a NULL timeout is implemented as a 1 s poll because
 *     POSIX select() cannot be interrupted by closesocket() the way the
 *     original code expects; StopServer() closes the listening sockets to
 *     wake the server thread, the 1 s poll bounds the shutdown latency.
 */

#include "win32-socket.h"

#include <errno.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

int WSAGetLastError(void)
{
	switch (errno)
	{
#if defined(EWOULDBLOCK) && defined(EAGAIN) && (EAGAIN != EWOULDBLOCK)
	case EWOULDBLOCK:
	case EAGAIN:
#else
	case EWOULDBLOCK:
#endif
	case EINPROGRESS:				// non-blocking connect() pending
		return WSAEWOULDBLOCK;
	case EINTR:
		return WSAEINTR;
	default:
		return 0;
	}
}

int WSAStartup(WORD wVersionRequested, LPWSADATA lpWSAData)
{
	return 0;
}

int WSACleanup(void)
{
	return 0;
}

int closesocket(SOCKET s)
{
	shutdown(s, SHUT_RDWR);			// fails harmlessly on a socket that never connected
	return close(s) == 0 ? 0 : SOCKET_ERROR;	// winsock: 0, or SOCKET_ERROR for an invalid socket
}

int
win32_select(int __fd_count, fd_set *__read_fds, fd_set *__write_fds, fd_set *__exception_fds,
             struct timeval *__timeout)
{
	struct timeval timeout;
	if (__timeout == NULL) {
		// Poll: cannot be interrupted by closesocket() on POSIX (see file comment).
		timeout.tv_sec = 1;
		timeout.tv_usec = 0;
		__timeout = &timeout;
	}
	// Winsock does not look at the count, and the HP-IL connection of the HP-71B passes 0. For POSIX that means no
	// socket at all: a connection that takes any time at all was then given up.
	(void) __fd_count;
	return select(FD_SETSIZE, __read_fds, __write_fds, __exception_fds, __timeout);
}

int win32_ioctlsocket(SOCKET s, long cmd, unsigned long FAR *argp)
{
	if (cmd == (long) WINSOCK_FIONBIO)
	{
		int flags;

		if (argp == NULL)
		{
			errno = EFAULT;
			return SOCKET_ERROR;
		}

		flags = fcntl(s, F_GETFL, 0);
		if (flags == -1)
			return SOCKET_ERROR;

		flags = (*argp != 0) ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK);
		if (fcntl(s, F_SETFL, flags) == -1)
			return SOCKET_ERROR;

		return 0;
	}

	errno = EINVAL;
	return SOCKET_ERROR;
}
