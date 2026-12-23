// HP-IL TCP/IP transport contracts. Run with tools/check or :app:nativeSocketTest.
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "win32-socket.h"

int main(void) {
	static const struct { int posix, winsock; } errors[] = {
		{ EINPROGRESS, WSAEWOULDBLOCK }, { EWOULDBLOCK, WSAEWOULDBLOCK },
		{ EINTR, WSAEINTR }, { 0, 0 }
	};
	for (size_t i = 0; i < sizeof errors / sizeof errors[0]; ++i) {
		errno = errors[i].posix;
		assert(WSAGetLastError() == errors[i].winsock);
	}

	int sv[2];
	assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
	for (int enable = 1; enable >= 0; --enable) {
		unsigned long flag = enable;
		assert(win32_ioctlsocket(sv[0], WINSOCK_FIONBIO, &flag) == 0);
		int flags = fcntl(sv[0], F_GETFL, 0);
		assert(flags != -1 && !!(flags & O_NONBLOCK) == enable);
	}
	unsigned long flag = 0;
	assert(win32_ioctlsocket(sv[0], 12345, &flag) == SOCKET_ERROR && errno == EINVAL);
	assert(win32_ioctlsocket(sv[0], WINSOCK_FIONBIO, NULL) == SOCKET_ERROR && errno == EFAULT);

	fd_set readable;
	FD_ZERO(&readable);
	FD_SET(sv[0], &readable);
	assert(write(sv[1], "x", 1) == 1);
	assert(win32_select(sv[0] + 1, &readable, NULL, NULL, NULL) == 1);
	assert(FD_ISSET(sv[0], &readable));
	char byte;
	assert(recv(sv[0], &byte, 1, 0) == 1 && byte == 'x');

	// Once drained, select must wait for the requested interval and clear the set.
	const long timeout_us = 10000;
	struct timeval timeout = { .tv_usec = timeout_us };
	struct timespec before, after;
	assert(clock_gettime(CLOCK_MONOTONIC, &before) == 0);
	assert(win32_select(sv[0] + 1, &readable, NULL, NULL, &timeout) == 0);
	assert(clock_gettime(CLOCK_MONOTONIC, &after) == 0);
	assert(!FD_ISSET(sv[0], &readable));
	long long elapsed_ns = (after.tv_sec - before.tv_sec) * 1000000000LL + after.tv_nsec - before.tv_nsec;
	assert(elapsed_ns >= timeout_us * 1000);

	// Winsock ignores the count: a connecting socket asked for with 0 must be seen as ready all the same.
	fd_set writable;
	FD_ZERO(&writable);
	FD_SET(sv[0], &writable);
	timeout.tv_sec = 0;
	timeout.tv_usec = timeout_us;
	assert(win32_select(0, NULL, &writable, NULL, &timeout) == 1);
	assert(FD_ISSET(sv[0], &writable));

	assert(closesocket(sv[0]) == 0);
	assert(closesocket(sv[1]) == 0);
	assert(closesocket(sv[1]) == SOCKET_ERROR);
	puts("win32-socket shim: all tests passed");
	return 0;
}
