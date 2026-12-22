/* getrlimit, from ulimit and getdtablesize: a limit A/UX doesn't tell is none. */
#include <errno.h>
#include <sys/resource.h>
#include <unistd.h>

long ulimit(int cmd, ...);	/* A/UX's: 1 is the largest file, in blocks of 512 */

int
getrlimit(int resource, struct rlimit *limit)
{
	long blocks;

	if (resource < 0 || resource >= RLIM_NLIMITS) {
		errno = EINVAL;
		return -1;
	}
	limit->rlim_cur = RLIM_INFINITY;
	if (resource == RLIMIT_NOFILE)
		limit->rlim_cur = getdtablesize();
	else if (resource == RLIMIT_FSIZE && (blocks = ulimit(1)) >= 0 &&
		 blocks < RLIM_INFINITY / 512)
		limit->rlim_cur = blocks * 512;
	limit->rlim_max = limit->rlim_cur;
	return 0;
}
