/*
 * Limits on what a process may use. A/UX 3's sys/resource.h numbers them, but its libc
 * has no getrlimit: libaux's says what ulimit and getdtablesize know. RLIMIT_NOFILE is
 * ours.
 */
#ifndef _SYS_RESOURCE_H
#define _SYS_RESOURCE_H

#define RLIMIT_CPU	0
#define RLIMIT_FSIZE	1
#define RLIMIT_DATA	2
#define RLIMIT_STACK	3
#define RLIMIT_CORE	4
#define RLIMIT_RSS	5
#define RLIMIT_NOFILE	6
#define RLIM_NLIMITS	7

#define RLIM_INFINITY	0x7fffffff

typedef int rlim_t;

struct rlimit {
	rlim_t rlim_cur;
	rlim_t rlim_max;
};

int getrlimit(int resource, struct rlimit *limit);

#endif
