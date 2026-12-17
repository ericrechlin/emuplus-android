#pragma once
/* Force-included in host builds: declarations that Android's bionic headers
   provide implicitly. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif
#define _LARGEFILE64_SOURCE 1
#include <sys/types.h>
#include <sys/time.h>
