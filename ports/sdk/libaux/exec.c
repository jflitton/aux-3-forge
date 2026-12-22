/* execl, execv and execvp, on the system's execve. */
#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int
execv(const char *path, char *const argv[])
{
	return execve(path, argv, environ);
}

int
execl(const char *path, const char *arg, ...)
{
	va_list ap;
	int n = 1, i;

	va_start(ap, arg);
	while (arg && va_arg(ap, char *))
		n++;
	va_end(ap);
	{
		char *argv[n + 1];

		argv[0] = (char *)arg;
		va_start(ap, arg);
		for (i = 1; i <= n; i++)
			argv[i] = arg ? va_arg(ap, char *) : NULL;
		va_end(ap);
		return execve(path, argv, environ);
	}
}

/* A file the kernel can't run is a script for the shell. */
static void
run(const char *path, char *const argv[])
{
	char **args;
	int n;

	execve(path, argv, environ);
	if (errno != ENOEXEC)
		return;
	for (n = 0; argv[n]; n++)
		;
	if (!(args = malloc((n + 2) * sizeof *args)))
		return;
	args[0] = "sh";
	args[1] = (char *)path;
	if (n)
		memcpy(args + 2, argv + 1, n * sizeof *args);
	else
		args[2] = NULL;
	execve("/bin/sh", args, environ);
	free(args);
}

int
execvp(const char *name, char *const argv[])
{
	const char *dir = getenv("PATH"), *end;
	char *path;
	int denied = 0;

	if (!*name) {
		errno = ENOENT;
		return -1;
	}
	if (strchr(name, '/')) {
		run(name, argv);
		return -1;
	}
	if (!dir)
		dir = ":/bin:/usr/bin";
	if (!(path = malloc(strlen(dir) + strlen(name) + 2)))
		return -1;
	for (;; dir = end + 1) {
		if (!(end = strchr(dir, ':')))
			end = dir + strlen(dir);
		memcpy(path, dir, end - dir);
		path[end - dir] = '\0';
		if (end > dir)
			strcat(path, "/");
		strcat(path, name);
		run(path, argv);
		if (errno == EACCES)
			denied = 1;
		else if (errno != ENOENT && errno != ENOTDIR)
			break;
		if (!*end) {
			errno = denied ? EACCES : ENOENT;
			break;
		}
	}
	denied = errno;
	free(path);
	errno = denied;
	return -1;
}
