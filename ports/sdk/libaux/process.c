/* Running shell commands: system, popen and pclose, with A/UX's /bin/sh. */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

static pid_t pids[_NFILE];	/* the child of popen's stream on each descriptor */

static void
shell(const char *command)
{
	char *argv[4];

	argv[0] = "sh";
	argv[1] = "-c";
	argv[2] = (char *)command;
	argv[3] = NULL;
	execve("/bin/sh", argv, environ);
	_exit(127);
}

/* A/UX extends the 16 bits of status by its sign: 200 << 8 would come out below 0. */
static int
status_of(pid_t pid)
{
	int status;

	while (waitpid(pid, &status, 0) < 0)
		if (errno != EINTR)
			return -1;
	return status & 0xffff;
}

/* The interrupt and quit keys are the command's while it runs, not ours. */
int
system(const char *command)
{
	struct sigaction ignore, intr, quit;
	sigset_t chld, mask;
	pid_t pid;
	int status;

	if (!command)
		return access("/bin/sh", X_OK) == 0;
	ignore.sa_handler = SIG_IGN;
	ignore.sa_flags = 0;
	sigemptyset(&ignore.sa_mask);
	sigemptyset(&chld);
	sigaddset(&chld, SIGCHLD);
	sigaction(SIGINT, &ignore, &intr);
	sigaction(SIGQUIT, &ignore, &quit);
	sigprocmask(SIG_BLOCK, &chld, &mask);
	if ((pid = fork()) == 0) {
		sigaction(SIGINT, &intr, NULL);
		sigaction(SIGQUIT, &quit, NULL);
		sigprocmask(SIG_SETMASK, &mask, NULL);
		shell(command);
	}
	status = pid < 0 ? -1 : status_of(pid);
	sigaction(SIGINT, &intr, NULL);
	sigaction(SIGQUIT, &quit, NULL);
	sigprocmask(SIG_SETMASK, &mask, NULL);
	return status;
}

FILE *
popen(const char *command, const char *mode)
{
	int fds[2], ours, theirs, i;
	FILE *f;
	pid_t pid;

	if ((mode[0] != 'r' && mode[0] != 'w') || mode[1]) {
		errno = EINVAL;
		return NULL;
	}
	if (pipe(fds) < 0)
		return NULL;
	ours = mode[0] == 'w';
	theirs = !ours;
	if (!(f = fdopen(fds[ours], mode))) {
		close(fds[0]);
		close(fds[1]);
		return NULL;
	}
	if ((pid = fork()) == 0) {
		/* other popens' pipes too, or their commands wouldn't see them close */
		for (i = 0; i < _NFILE; i++)
			if (pids[i])
				close(i);
		close(fds[ours]);
		if (fds[theirs] != theirs) {
			dup2(fds[theirs], theirs);
			close(fds[theirs]);
		}
		shell(command);
	}
	close(fds[theirs]);
	if (pid < 0) {
		fclose(f);
		return NULL;
	}
	pids[fds[ours]] = pid;
	return f;
}

int
pclose(FILE *f)
{
	pid_t pid = pids[fileno(f)];

	if (!pid) {
		errno = ECHILD;
		return -1;
	}
	pids[fileno(f)] = 0;
	fclose(f);
	return status_of(pid);
}
