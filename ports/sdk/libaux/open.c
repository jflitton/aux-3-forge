/*
 * open with O_NOFOLLOW, which A/UX lacks: a path that is a symbolic link fails with ELOOP.
 * Links on the way to it are followed, as elsewhere. Programs that take names from
 * strangers, such as patch, keep to their own folder with it. It isn't proof against
 * someone who swaps the file for a link between the check and the open.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <sys/stat.h>

int __aux_open(const char *path, int flags, int mode);

int
open(const char *path, int flags, ...)
{
	struct stat st;
	va_list ap;
	int mode = 0;

	if (flags & O_CREAT) {
		va_start(ap, flags);
		mode = va_arg(ap, int);
		va_end(ap);
	}
	if ((flags & O_NOFOLLOW) && lstat(path, &st) == 0 && S_ISLNK(st.st_mode)) {
		errno = ELOOP;
		return -1;
	}
	return __aux_open(path, flags & ~O_NOFOLLOW, mode);
}
