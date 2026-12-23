/*
 * Installing, removing and verifying packages.
 *
 * Installing reads the package once, as it's decompressed. Each file is written to a
 * temporary name in its own directory (.pkg-PID-N) and only renamed into place once the
 * whole package has been read, its checksum matched and no file found in the way; until
 * then nothing visible changes, and on any failure the temporaries, and directories made
 * for them, are removed again. A file in the way is one that exists and doesn't belong to
 * an older version of the same package. There's no --force.
 *
 * A directory that isn't there yet is made under a temporary name too, and what goes in
 * it is written there under its own name, so that one rename puts it all in place. For a
 * package with hundreds of files, that saves the kernel a lot of looking up of names and
 * writing of directories.
 *
 * A config file (a "config /path" line in +PKG) is the Mac's owner's to change. One that
 * has been changed is kept: an upgrade puts the package's new one beside it as
 * FILE.pkgnew if the package changed it too, and removing the package leaves it.
 */
#include "pkg.h"
#include "gunzip.h"
#include "tar.h"

#define METAMAX	65536

/* how a pending file goes into place */
#define PUT	0
#define KEEP	1	/* not put: the config file there was changed, and the package's wasn't */
#define SAME	2	/* not put: the config file there is the package's already */
#define PKGNEW	3	/* put beside the config file there, as FILE.pkgnew */

struct pending {
	char *tmp, *target;
	int cfg, how;		/* a config file; PUT... */
	int fresh;		/* for PKGNEW: no version before this one had it */
};

/* A directory being made, with all that's in it, under a temporary name */
struct newdir {
	char *path, *tmp;
};

struct inst {
	const char *file, *server, *expect;
	struct record new, old;
	int have_old, got_meta, same;
	char *meta;
	size_t metalen;
	struct entry cur;	/* the member being read */
	long mtime;
	char *target;		/* where it goes, */
	char *tmp;		/* and where it's being written, if it's a file or link */
	int fd;
	int cfg, cfgdisk;	/* the file being read is a config file; there's one on the disk */
	long cfgsize;		/* ...of this size and checksum: -1 if it can't be read */
	char cfgsum[65];
	sha256_ctx sha;
	int summed;		/* the package gave the file's SHA-256: it's in cur */
	struct pending *pend;
	int npend, cappend;
	char **made;		/* directories made, in order */
	int nmade, capmade;
	struct newdir *newdirs;	/* those of them that aren't in another */
	int nnewdirs;
	char *lastdir;		/* the directory parents() last looked for or made, */
	int lastnew;		/* and whether it's in one of newdirs */
	int counter, root_user;
	char err[600];
};

static void
fail(struct inst *s, const char *fmt, ...)
{
	va_list ap;

	if (s->err[0])
		return;
	va_start(ap, fmt);
	vsnprintf(s->err, sizeof(s->err), fmt, ap);
	va_end(ap);
}

static void
made(struct inst *s, const char *path)
{
	struct entry e;

	if (s->nmade == s->capmade) {
		s->capmade = s->capmade ? 2 * s->capmade : 16;
		s->made = xrealloc(s->made, s->capmade * sizeof(char *));
	}
	s->made[s->nmade++] = xstrdup(path);
	memset(&e, 0, sizeof(e));
	e.type = 'd';
	e.path = (char *)path + strlen(root) + 1;
	addentry(&s->new, &e);
}

/* A new temporary name beside target */
static char *
tmpname(struct inst *s, const char *target)
{
	char *dir = xstrdup(target), *t;

	*strrchr(dir, '/') = 0;
	t = xsprintf("%s/.pkg-%d-%d", dir, (int)getpid(), s->counter++);
	free(dir);
	return t;
}

/* Where path is until everything's put in place, if it's in a directory being made, or is
   one: a new string, or NULL if it isn't */
static char *
newplace(struct inst *s, const char *path)
{
	int i;

	for (i = 0; i < s->nnewdirs; i++) {
		struct newdir *d = &s->newdirs[i];
		size_t n = strlen(d->path);

		if (!strncmp(path, d->path, n) && (path[n] == '/' || !path[n]))
			return xsprintf("%s%s", d->tmp, path + n);
	}
	return NULL;
}

/* Make the directory path, and those it's in, where they aren't there yet: -1, with errno
   set, if one can't be made */
static int
makedirs(struct inst *s, const char *path)
{
	char *p = xstrdup(path), *q, *at;
	struct entry *was;
	struct stat st;
	int r = 0;

	for (q = p + strlen(root) + 1; !r; q++) {
		int last = !*q;

		if (*q != '/' && !last)
			continue;
		*q = 0;
		at = newplace(s, p);
		if ((was = findentry(&s->new, p + strlen(root) + 1))) {
			/* in the package, and perhaps a link, which isn't to be followed */
			if (was->type != 'd') {
				errno = ENOTDIR;
				r = -1;
			}
		} else if (!at && stat(p, &st) == 0) {
			if (!S_ISDIR(st.st_mode)) {
				errno = ENOTDIR;
				r = -1;
			}
		} else if (!at && lstat(p, &st) == 0) {
			errno = EEXIST;		/* a link to nothing */
			r = -1;
		} else {
			int top = !at;

			if (top)
				at = tmpname(s, p);
			if (mkdir(at, 0755) < 0)
				r = -1;
			else {
				made(s, p);
				if (top) {
					s->newdirs = xrealloc(s->newdirs,
						(s->nnewdirs + 1) * sizeof(*s->newdirs));
					s->newdirs[s->nnewdirs].path = xstrdup(p);
					s->newdirs[s->nnewdirs++].tmp = xstrdup(at);
				}
			}
		}
		free(at);
		if (last)
			break;
		*q = '/';
	}
	free(p);
	return r;
}

/* Make the directories target is in, setting lastnew. A package's files come a directory
   at a time, and looking for each directory of a path costs the kernel a search of those
   above it, so the last one is remembered. */
static int
parents(struct inst *s, const char *target)
{
	char *dir = xstrdup(target), *at;

	*strrchr(dir, '/') = 0;
	if (s->lastdir && !strcmp(dir, s->lastdir)) {
		free(dir);
		return 0;
	}
	if (makedirs(s, dir) < 0) {
		fail(s, "can't make %s: %s", dir, strerror(errno));
		free(dir);
		return -1;
	}
	free(s->lastdir);
	s->lastdir = dir;
	at = newplace(s, dir);
	s->lastnew = at != NULL;
	free(at);
	return 0;
}

/*
 * The SHA-256 that tools/pkg-build.py puts in a file's header, where a link's target would
 * be, as "sha256:" and 64 hex digits: 0 if there is one, with sum set. It's for the
 * package's record, and saves working it out. That what's written is what was packed is
 * for the package's own SHA-256 and gzip's CRC to check.
 */
static int
headersum(struct tarentry *e, char sum[65])
{
	unsigned char d[32];

	if (strncmp(e->linkname, "sha256:", 7) || unhex(e->linkname + 7, d, 32) < 0)
		return -1;
	hex(d, 32, sum);
	return 0;
}

/* fail with a description of what's at target, if anything is */
static int
in_the_way(struct inst *s, const char *path, const char *target)
{
	struct stat st;
	struct entry *mine;
	char *who;

	if (lstat(target, &st) < 0)
		return 0;
	mine = s->have_old ? findentry(&s->old, path) : NULL;
	if (mine && mine->type != 'd' && !S_ISDIR(st.st_mode))
		return 0;
	if (S_ISDIR(st.st_mode))
		fail(s, "/%s is already there, as a directory", path);
	else if ((who = owner(path, 0))) {
		fail(s, "/%s is already there, from package %s", path, who);
		free(who);
	} else
		fail(s, "/%s is already there, and no package installed it", path);
	return -1;
}

/* Whether path, which is on the disk, is another package's */
static int
theirs(struct inst *s, const char *path)
{
	char *who;

	if (s->have_old && findentry(&s->old, path))
		return 0;
	if (!(who = owner(path, 0)))
		return 0;
	free(who);
	return 1;
}

/*
 * What becomes of the config file that's on the disk where the one just read goes. It's
 * replaced if it's as the version before this one installed it. Otherwise it's kept: if
 * it's the same as the package's, or the package's hasn't changed since that version,
 * there's nothing more to do; if not, the package's goes beside it as FILE.pkgnew.
 */
static void
config(struct inst *s, struct pending *pd)
{
	struct entry *was = s->have_old ? findentry(&s->old, s->cur.path) : NULL;

	if (was && was->type != 'f')
		was = NULL;
	if (was && s->cfgsize == was->size && !strcmp(s->cfgsum, was->sha256))
		return;
	if (s->cfgsize == s->cur.size && !strcmp(s->cfgsum, s->cur.sha256))
		pd->how = SAME;
	else if (was && was->size == s->cur.size && !strcmp(was->sha256, s->cur.sha256))
		pd->how = KEEP;
	else {
		pd->how = PKGNEW;
		pd->fresh = !was;
	}
}

static int
begin(void *arg, struct tarentry *e)
{
	struct inst *s = arg;
	const char *why;
	struct entry *was;
	struct stat st;

	if (!s->got_meta) {
		if (strcmp(e->name, "+PKG") || e->type != '0' || e->size > METAMAX) {
			fail(s, "it doesn't start with +PKG: not a package");
			return -1;
		}
		s->meta = xmalloc(e->size + 1);
		s->metalen = 0;
		return 0;
	}
	memset(&s->cur, 0, sizeof(s->cur));
	if ((why = validpath(e->name)) || (e->name[0] == '+' && (why = "reserved name"))) {
		fail(s, "it has a file that isn't allowed (%s: %s)", e->name, why);
		return -1;
	}
	if (findentry(&s->new, e->name) && e->type != '5') {
		fail(s, "%s is in it twice", e->name);
		return -1;
	}
	s->cur.path = e->name;
	s->cur.mode = e->mode & 07777;
	s->cur.uid = e->uid;
	s->cur.gid = e->gid;
	s->cur.size = e->size;
	s->mtime = e->mtime;
	s->target = xsprintf("%s/%s", root, e->name);

	switch (e->type) {
	case '5':
		s->cur.type = 'd';
		if ((was = findentry(&s->new, e->name))) {
			if (was->type != 'd') {
				fail(s, "%s is in it twice", e->name);
				return -1;
			}
		} else if (lstat(s->target, &st) == 0) {
			if (!S_ISDIR(st.st_mode))
				return in_the_way(s, e->name, s->target);
			/* there already: ours only if the old version made it */
			if (s->have_old && findentry(&s->old, e->name))
				addentry(&s->new, &s->cur);
		} else if (makedirs(s, s->target) < 0) {
			fail(s, "can't make %s: %s", s->target, strerror(errno));
			return -1;
		} else {
			char *at = newplace(s, s->target);

			chmod(at, s->cur.mode);
			if (s->root_user)
				chown(at, s->cur.uid, s->cur.gid);
			free(at);
		}
		return 0;
	case '0':
	case '2':
		s->cur.type = e->type == '0' ? 'f' : 'l';
		if (parents(s, s->target) < 0)
			return -1;
		/* nothing can be in the way in a directory that's being made */
		s->cfg = !s->lastnew && s->cur.type == 'f' &&
			metahas(&s->new.m, "config", e->name);
		s->cfgdisk = 0;
		/* a config file that's there, and not another package's, is kept or
		   replaced (config(), below): it isn't in the way */
		if (s->lastnew)
			;
		else if (s->cfg && lstat(s->target, &st) == 0 && S_ISREG(st.st_mode) &&
		    !theirs(s, e->name)) {
			s->cfgdisk = 1;
			s->cfgsize = st.st_size;
			if (hashfile(s->target, s->cfgsum) < 0)
				s->cfgsize = -1;
		} else if (in_the_way(s, e->name, s->target) < 0)
			return -1;
		s->tmp = s->lastnew ? newplace(s, s->target) : tmpname(s, s->target);
		if (s->cur.type == 'l') {
			if (!e->linkname[0]) {
				fail(s, "%s is a link to nothing", e->name);
				return -1;
			}
			s->cur.target = e->linkname;
			if (symlink(e->linkname, s->tmp) < 0) {
				fail(s, "can't make %s: %s", s->tmp, strerror(errno));
				return -1;
			}
		} else {
			s->fd = open(s->tmp, O_WRONLY | O_CREAT | O_EXCL, s->cur.mode & 0777);
			if (s->fd < 0) {
				fail(s, "can't make %s: %s", s->tmp, strerror(errno));
				return -1;
			}
			s->summed = headersum(e, s->cur.sha256) == 0;
			if (!s->summed)
				sha256_init(&s->sha);
		}
		if (s->lastnew)
			return 0;	/* it's where it should be in there */
		if (s->npend == s->cappend) {
			s->cappend = s->cappend ? 2 * s->cappend : 64;
			s->pend = xrealloc(s->pend, s->cappend * sizeof(*s->pend));
		}
		memset(&s->pend[s->npend], 0, sizeof(*s->pend));
		s->pend[s->npend].tmp = xstrdup(s->tmp);
		s->pend[s->npend].target = xstrdup(s->target);
		s->pend[s->npend].cfg = s->cfg;
		s->npend++;
		return 0;
	default:
		fail(s, "%s is a kind of file pkg can't install (type %c)", e->name, e->type);
		return -1;
	}
}

static int
data(void *arg, const unsigned char *p, size_t n)
{
	struct inst *s = arg;

	if (!s->got_meta) {
		memcpy(s->meta + s->metalen, p, n);
		s->metalen += n;
		return 0;
	}
	if (!s->summed)
		sha256_update(&s->sha, p, n);
	while (n > 0) {
		ssize_t w = write(s->fd, p, n);

		if (w <= 0) {
			fail(s, "can't write %s: %s", s->target,
				w < 0 ? strerror(errno) : "disk full?");
			return -1;
		}
		p += w, n -= w;
	}
	return 0;
}

static int
end(void *arg)
{
	struct inst *s = arg;
	const char *why;

	if (!s->got_meta) {
		s->meta[s->metalen] = 0;
		s->got_meta = 1;
		if (parsemeta(s->meta, &s->new.m, &why) < 0) {
			fail(s, "its +PKG is no good: %s", why);
			return -1;
		}
		if (s->expect && strcmp(s->new.m.name, s->expect)) {
			fail(s, "it's package %s, not %s", s->new.m.name, s->expect);
			return -1;
		}
		if (readrecord(s->new.m.name, &s->old) == 0) {
			s->have_old = 1;
			/* the same version from somewhere else replaces it */
			if (!strcmp(s->old.m.version, s->new.m.version) &&
			    (s->old.server && s->server ? !strcmp(s->old.server, s->server) :
			    s->old.server == s->server)) {
				s->same = 1;
				return 1;
			}
		}
		return 0;
	}
	if (s->cur.type == 'f') {
		unsigned char d[32];
		struct utimbuf ut;
		struct stat st;
		int stated = fstat(s->fd, &st) == 0;

		if (close(s->fd) < 0) {
			s->fd = -1;
			fail(s, "can't write %s: %s", s->target, strerror(errno));
			return -1;
		}
		s->fd = -1;
		if (!s->summed) {
			sha256_final(&s->sha, d);
			hex(d, 32, s->cur.sha256);
		}
		/* It was made with its mode, and most likely its owner: setting them again
		   would cost the kernel two more searches for it by name. The owner goes
		   first, as changing it can clear setuid. */
		if (s->root_user && (!stated || (int)st.st_uid != s->cur.uid ||
		    (int)st.st_gid != s->cur.gid)) {
			chown(s->tmp, s->cur.uid, s->cur.gid);
			stated = 0;
		}
		if (!stated || (st.st_mode & 07777) != s->cur.mode)
			chmod(s->tmp, s->cur.mode);
		ut.actime = ut.modtime = s->mtime;
		utime(s->tmp, &ut);
		if (s->cfgdisk)
			config(s, &s->pend[s->npend - 1]);
	}
	if (s->cur.type != 'd')
		addentry(&s->new, &s->cur);
	free(s->tmp);
	free(s->target);
	s->tmp = s->target = NULL;
	return 0;
}

/* longest first, so a directory goes after what's in it */
static void
rmdirs(char **dirs, int n)
{
	int i, j;

	for (i = 1; i < n; i++)
		for (j = i; j > 0 && strlen(dirs[j - 1]) < strlen(dirs[j]); j--) {
			char *t = dirs[j];

			dirs[j] = dirs[j - 1];
			dirs[j - 1] = t;
		}
	for (i = 0; i < n; i++)
		rmdir(dirs[i]);
}

/* Removes the directories being made that aren't in place yet, and what's in them */
static void
drop_newdirs(struct inst *s)
{
	int i, n = 0;

	for (i = 0; s->nnewdirs && i < s->new.n; i++) {
		char *path, *at;

		if (s->new.e[i].type == 'd')
			continue;
		path = xsprintf("%s/%s", root, s->new.e[i].path);
		if ((at = newplace(s, path)))
			unlink(at);
		free(at);
		free(path);
	}
	for (i = 0; i < s->nmade; i++) {
		char *at = newplace(s, s->made[i]);

		free(s->made[i]);
		if (at)
			s->made[n++] = at;
	}
	s->nmade = n;
	rmdirs(s->made, n);
}

/* Puts the directories being made in place: 0, or -1 having said why */
static int
place_newdirs(struct inst *s)
{
	while (s->nnewdirs) {
		struct newdir *d = &s->newdirs[s->nnewdirs - 1];

		if (rename(d->tmp, d->path) < 0) {
			warn("can't put %s in place: %s; %s is only partly installed", d->path,
				strerror(errno), s->new.m.name);
			drop_newdirs(s);
			return -1;
		}
		free(d->tmp);
		free(d->path);
		s->nnewdirs--;
	}
	return 0;
}

static void
undo(struct inst *s)
{
	int i;

	if (s->fd >= 0)
		close(s->fd);
	if (s->tmp)
		unlink(s->tmp);
	for (i = 0; i < s->npend; i++)
		unlink(s->pend[i].tmp);
	drop_newdirs(s);
}

/* Removes the file or link that e of m's package installed at p, but keeps a config file
   that has been changed, saying so: -1, having said why, if it can't. The FILE.pkgnew
   an upgrade put beside a config file goes too. */
static int
remove_entry(struct meta *m, struct entry *e, const char *p)
{
	if (e->type == 'f' && metahas(m, "config", e->path)) {
		char *new = xsprintf("%s.pkgnew", p), sum[65];
		struct stat st;

		unlink(new);
		free(new);
		if (lstat(p, &st) == 0 && (!S_ISREG(st.st_mode) || st.st_size != e->size ||
		    hashfile(p, sum) < 0 || strcmp(sum, e->sha256))) {
			say("/%s was changed here, so it's kept\n", e->path);
			return 0;
		}
	}
	if (unlink(p) < 0 && errno != ENOENT) {
		warn("can't remove %s: %s", p, strerror(errno));
		return -1;
	}
	return 0;
}

/* What an upgrade leaves behind: the old version's files that the new one doesn't
   have. */
static void
remove_leftovers(struct inst *s)
{
	char **dirs = xmalloc(s->old.n * sizeof(char *) + 1);
	int i, nd = 0;

	for (i = 0; i < s->old.n; i++) {
		struct entry *e = &s->old.e[i];
		char *p;

		if (findentry(&s->new, e->path))
			continue;
		p = xsprintf("%s/%s", root, e->path);
		if (e->type == 'd')
			dirs[nd++] = p;
		else {
			remove_entry(&s->old.m, e, p);
			free(p);
		}
	}
	rmdirs(dirs, nd);
	for (i = 0; i < nd; i++)
		free(dirs[i]);
	free(dirs);
}

/*
 * Shells: a package's "shell PATH" lines name its programs that are login shells.
 * Installing it adds them to /etc/shells, the list A/UX's chsh, ftpd and Login check;
 * removing it takes them out, and is refused while one is someone's login shell.
 */

/* What m's "key value" lines say for key, NULL-terminated */
static char **
values(struct meta *m, const char *key)
{
	char **v = xmalloc(sizeof(char *));
	const char *s = m->extra, *e;
	size_t k = strlen(key);
	int n = 0;

	while (s && (e = strchr(s, '\n'))) {
		if (!strncmp(s, key, k) && s[k] == ' ') {
			v = xrealloc(v, (n + 2) * sizeof(char *));
			v[n] = xmalloc(e - s - k);
			memcpy(v[n], s + k + 1, e - s - k - 1);
			v[n++][e - s - k - 1] = 0;
		}
		s = e + 1;
	}
	v[n] = NULL;
	return v;
}

/* m's shells, NULL-terminated */
static char **
shells(struct meta *m)
{
	return values(m, "shell");
}

static int
listed(char **v, const char *s)
{
	for (; v && *v; v++)
		if (!strcmp(*v, s))
			return 1;
	return 0;
}

static void
freev(char **v)
{
	char **p;

	for (p = v; p && *p; p++)
		free(*p);
	free(v);
}

/* Whether shell is in /etc/shells (-1 if that can't be read), having added it (add > 0)
   or taken it out (add < 0) if need be. The file keeps its owner and mode. */
static int
etcshells(const char *shell, int add)
{
	char *path = rootpath("/etc/shells"), *text, *out, *p, *line;
	size_t len, n = 0, l;
	struct stat st;
	int was = 0;

	if (stat(path, &st) < 0 || !(text = readfile(path, &len, 1 << 20))) {
		if (add > 0)
			warn("can't add %s to /etc/shells: %s", shell, strerror(errno));
		else if (add < 0)
			warn("can't take %s out of /etc/shells: %s", shell, strerror(errno));
		free(path);
		return -1;
	}
	out = xmalloc(len + strlen(shell) + 2);
	p = text;
	while ((line = nextline(&p))) {
		if (!strcmp(line, shell)) {
			was = 1;
			if (add < 0)
				continue;
		}
		l = strlen(line);
		memcpy(out + n, line, l);
		out[n + l] = '\n';
		n += l + 1;
	}
	if ((add > 0 && !was) || (add < 0 && was)) {
		if (add > 0) {
			l = strlen(shell);
			memcpy(out + n, shell, l);
			out[n + l] = '\n';
			n += l + 1;
		}
		if (writefile(path, out, n) < 0)
			warn("can't change /etc/shells: %s", strerror(errno));
		else {
			chown(path, st.st_uid, st.st_gid);
			chmod(path, st.st_mode & 07777);
			say(add > 0 ? "Added %s to /etc/shells\n" : "Took %s out of /etc/shells\n",
				shell);
		}
	}
	free(text);
	free(out);
	free(path);
	return was;
}

/* The users in /etc/passwd whose login shell is shell, as "a, b", or NULL */
static char *
users_of(const char *shell)
{
	char *path = rootpath("/etc/passwd"), *text = readfile(path, NULL, 4 << 20);
	char *p = text, *line, *who = NULL;

	while (p && (line = nextline(&p))) {
		char *f[7], *c = line;
		int n = 0;

		while (n < 7) {
			f[n++] = c;
			if (!(c = strchr(c, ':')))
				break;
			*c++ = 0;
		}
		if (n == 7 && !strcmp(f[6], shell)) {
			char *old = who;

			who = old ? xsprintf("%s, %s", old, f[0]) : xstrdup(f[0]);
			free(old);
		}
	}
	free(text);
	free(path);
	return who;
}

/* Why old's shells that keep (if any) doesn't have too can't go, or NULL if they can */
static char *
shells_in_use(struct meta *old, struct meta *keep)
{
	char **sh = shells(old), **k = keep ? shells(keep) : NULL, *who, *why = NULL;
	int i;

	for (i = 0; sh[i] && !why; i++)
		if (!listed(k, sh[i]) && (who = users_of(sh[i]))) {
			why = xsprintf("%s is the login shell of %s; change that with chsh first",
				sh[i], who);
			free(who);
		}
	freev(sh);
	freev(k);
	return why;
}

/* old's shells that keep (if any) doesn't have too out of /etc/shells */
static void
drop_shells(struct meta *old, struct meta *keep)
{
	char **sh = shells(old), **k = keep ? shells(keep) : NULL;
	int i;

	for (i = 0; sh[i]; i++)
		if (!listed(k, sh[i]))
			etcshells(sh[i], -1);
	freev(sh);
	freev(k);
}

/* Before anything is put in place: the package's shells are in it, and the old version's
   that it drops aren't in use */
static void
check_shells(struct inst *s)
{
	char **sh = shells(&s->new.m), *why;
	struct entry *e;
	int i;

	for (i = 0; sh[i]; i++)
		if (!(e = findentry(&s->new, sh[i] + 1)) || e->type == 'd')
			fail(s, "its shell %s isn't a file in it", sh[i]);
	freev(sh);
	if (s->have_old && (why = shells_in_use(&s->old.m, &s->new.m))) {
		fail(s, "%s", why);
		free(why);
	}
}

/*
 * Boot commands: a package's "boot COMMAND" lines are run at every boot, each by a line
 * pkg adds to /etc/inittab after the one that runs /etc/rc, so before the network
 * daemons and the login window:
 *
 *	pk00:2:wait:COMMAND </dev/syscon >/dev/syscon 2>&1	# pkg NAME
 *
 * init waits for it. Removing the package takes its lines out, and an upgrade changes them
 * to the new version's. A line is found again by what follows its third colon, so one
 * the user has turned off (action "off") is still the package's.
 */

/* m's boot commands, NULL-terminated */
static char **
boots(struct meta *m)
{
	return values(m, "boot");
}

/* what follows an inittab line's third colon, or NULL */
static const char *
initproc(const char *line)
{
	int i;

	for (i = 0; i < 3; i++)
		if (!(line = strchr(line, ':')))
			return NULL;
		else
			line++;
	return line;
}

/* Whether name's boot command cmd is in /etc/inittab (-1 if that can't be read), having
   added it (add > 0) or taken it out (add < 0) if need be. The file keeps its owner and
   mode. */
static int
etcinittab(const char *name, const char *cmd, int add)
{
	char *path = rootpath("/etc/inittab"), *text, *out, *p, *line, *proc, *mine;
	char **lines = NULL;
	size_t len, n = 0, l;
	struct stat st;
	int nl = 0, at = -1, was = 0, i, id;

	if (stat(path, &st) < 0 || !(text = readfile(path, &len, 1 << 20))) {
		if (add > 0)
			warn("can't add %s to /etc/inittab: %s", cmd, strerror(errno));
		else if (add < 0)
			warn("can't take %s out of /etc/inittab: %s", cmd, strerror(errno));
		free(path);
		return -1;
	}
	mine = xsprintf("%s </dev/syscon >/dev/syscon 2>&1\t# pkg %s", cmd, name);
	p = text;
	while ((line = nextline(&p))) {
		lines = xrealloc(lines, (nl + 1) * sizeof(char *));
		lines[nl++] = line;
		proc = (char *)initproc(line);
		if (proc && !strcmp(proc, mine))
			was = 1;
		/* new lines go after /etc/rc's and any of pkg's that follow it */
		if (proc && (!strncmp(proc, "/etc/rc ", 8) || !strcmp(proc, "/etc/rc")))
			at = nl;
		else if (at == nl - 1 && !strncmp(line, "pk", 2) && proc && strstr(proc, "\t# pkg "))
			at = nl;
	}
	if ((add > 0 && !was) || (add < 0 && was)) {
		char ids[100] = {0};

		for (i = 0; i < nl; i++)
			if (lines[i][0] == 'p' && lines[i][1] == 'k' && lines[i][2] >= '0' &&
			    lines[i][2] <= '9' && lines[i][3] >= '0' && lines[i][3] <= '9' &&
			    lines[i][4] == ':')
				ids[(lines[i][2] - '0') * 10 + lines[i][3] - '0'] = 1;
		for (id = 0; id < 100 && ids[id]; id++)
			;
		if (add > 0 && id == 100) {
			warn("can't add %s to /etc/inittab: no pkNN id left", cmd);
			goto done;
		}
		if (at < 0)
			at = nl;
		out = xmalloc(len + strlen(mine) + 32);
		for (i = 0; i <= nl; i++) {
			if (add > 0 && i == at)
				n += snprintf(out + n, len + strlen(mine) + 32 - n, "pk%02d:2:wait:%s\n",
					id, mine);
			if (i == nl)
				break;
			if (add < 0 && (proc = (char *)initproc(lines[i])) && !strcmp(proc, mine))
				continue;
			l = strlen(lines[i]);
			memcpy(out + n, lines[i], l);
			out[n + l] = '\n';
			n += l + 1;
		}
		if (writefile(path, out, n) < 0)
			warn("can't change /etc/inittab: %s", strerror(errno));
		else {
			chown(path, st.st_uid, st.st_gid);
			chmod(path, st.st_mode & 07777);
			say(add > 0 ? "Added %s to /etc/inittab, to run at every boot\n" :
				"Took %s out of /etc/inittab\n", cmd);
		}
		free(out);
	}
done:
	free(lines);
	free(mine);
	free(text);
	free(path);
	return was;
}

/* old's boot commands that keep (if any) doesn't have too out of /etc/inittab */
static void
drop_boots(struct meta *old, struct meta *keep)
{
	char **b = boots(old), **k = keep ? boots(keep) : NULL;
	int i;

	for (i = 0; b[i]; i++)
		if (!listed(k, b[i]))
			etcinittab(old->name, b[i], -1);
	freev(b);
	freev(k);
}

/* Before anything is put in place: each boot command's program is a file in the package */
static void
check_boots(struct inst *s)
{
	char **b = boots(&s->new.m), *prog;
	struct entry *e;
	int i;

	for (i = 0; b[i]; i++) {
		prog = xstrdup(b[i]);
		if (strchr(prog, ' '))
			*strchr(prog, ' ') = 0;
		if (!(e = findentry(&s->new, prog + 1)) || e->type == 'd')
			fail(s, "its boot command's program %s isn't a file in it", prog);
		free(prog);
	}
	freev(b);
}

/* Before anything is put in place: each config line names a file in the package */
static void
check_configs(struct inst *s)
{
	char **c = values(&s->new.m, "config");
	struct entry *e;
	int i;

	for (i = 0; c[i]; i++)
		if (!(e = findentry(&s->new, c[i] + 1)) || e->type != 'f')
			fail(s, "its config file %s isn't a file in it", c[i]);
	freev(c);
}

int
install_file(const char *file, const char *from, const char *server, const char *expect)
{
	static struct inst st;
	struct inst *s = &st;
	struct tar t;
	const char *gzerr = NULL;
	int fd, r, i, ok;
	mode_t mask;

	memset(s, 0, sizeof(*s));
	s->file = file;
	s->server = server;
	s->expect = expect;
	s->fd = -1;
	s->root_user = getuid() == 0;
	memset(&t, 0, sizeof(t));
	t.begin = begin;
	t.data = data;
	t.end = end;
	t.arg = s;

	if ((fd = open(file, O_RDONLY)) < 0) {
		warn("can't open %s: %s", file, strerror(errno));
		return -1;
	}
	mask = umask(0);	/* files are made with their modes */
	r = gunzip(fd, tar_feed, &t, &gzerr);
	umask(mask);
	close(fd);
	if (r == 0 && tar_finish(&t) < 0)
		r = -1;
	if (r == 0 && !s->got_meta)
		fail(s, "it's empty: not a package");
	if (r == -1 && !s->err[0])
		fail(s, "%s", t.err ? t.err : gzerr ? gzerr : "unreadable");
	if (r == 0 && !s->err[0] && !s->same) {
		check_shells(s);
		check_boots(s);
		check_configs(s);
	}

	ok = !s->err[0] && (r == 0 || s->same);
	if (!ok || s->same) {
		undo(s);
		if (s->same)
			say("%s %s is already installed\n", s->new.m.name, s->new.m.version);
		else
			warn("can't install %s: %s", file, s->err);
	} else {
		/* everything's read and checked: put it in place */
		if (place_newdirs(s) < 0) {
			for (i = 0; i < s->npend; i++)
				unlink(s->pend[i].tmp);
			ok = 0;
		}
		for (i = 0; ok && i < s->npend; i++) {
			struct pending *pd = &s->pend[i];
			char *new = pd->cfg ? xsprintf("%s.pkgnew", pd->target) : NULL;
			const char *to = pd->how == PKGNEW ? new : pd->target;

			if (pd->how == KEEP || pd->how == SAME)
				unlink(pd->tmp);
			else if (rename(pd->tmp, to) < 0) {
				warn("can't put %s in place: %s; %s is only partly installed", to,
					strerror(errno), s->new.m.name);
				for (; i < s->npend; i++)
					unlink(s->pend[i].tmp);
				ok = 0;
			}
			/* a FILE.pkgnew left by an earlier upgrade is out of date once
			   FILE is the package's */
			if (ok && pd->cfg && (pd->how == PUT || pd->how == SAME))
				unlink(new);
			free(new);
			if (!ok)
				break;
		}
		if (s->have_old)
			remove_leftovers(s);
		s->new.installed = time(NULL);
		s->new.from = xstrdup(from);
		s->new.server = server ? xstrdup(server) : NULL;
		if (writerecord(&s->new) < 0)
			ok = 0;
		if (ok && s->have_old) {
			int c = vercmp(s->new.m.version, s->old.m.version);

			if (c == 0)
				say("Reinstalled %s %s\n", s->new.m.name, s->new.m.version);
			else
				say("%s %s from %s to %s\n", c > 0 ? "Upgraded" : "Downgraded",
					s->new.m.name, s->old.m.version, s->new.m.version);
		} else if (ok)
			say("Installed %s %s\n", s->new.m.name, s->new.m.version);
		for (i = 0; ok && i < s->npend; i++)
			if (s->pend[i].how == PKGNEW) {
				const char *path = s->pend[i].target + strlen(root);

				say("%s was %s, so it's kept: the package's is %s.pkgnew\n", path,
					s->pend[i].fresh ? "here already" : "changed here", path);
			}
		if (ok) {
			char **sh = shells(&s->new.m), **b = boots(&s->new.m);

			if (s->have_old) {
				drop_shells(&s->old.m, &s->new.m);
				drop_boots(&s->old.m, &s->new.m);
			}
			for (i = 0; sh[i]; i++)
				etcshells(sh[i], 1);
			for (i = 0; b[i]; i++)
				etcinittab(s->new.m.name, b[i], 1);
			freev(sh);
			freev(b);
		}
	}
	for (i = 0; i < s->npend; i++) {
		free(s->pend[i].tmp);
		free(s->pend[i].target);
	}
	free(s->pend);
	for (i = 0; i < s->nmade; i++)
		free(s->made[i]);
	free(s->made);
	for (i = 0; i < s->nnewdirs; i++) {
		free(s->newdirs[i].path);
		free(s->newdirs[i].tmp);
	}
	free(s->newdirs);
	free(s->lastdir);
	free(s->tmp);
	free(s->target);
	free(s->meta);
	freerecord(&s->new);
	if (s->have_old)
		freerecord(&s->old);
	return ok ? 0 : -1;
}

struct peek {
	struct meta *m;
	char *buf;
	size_t len;
	const char *err;
	int got;
};

static int
peek_begin(void *arg, struct tarentry *e)
{
	struct peek *p = arg;

	if (strcmp(e->name, "+PKG") || e->type != '0' || e->size > METAMAX) {
		p->err = "it doesn't start with +PKG: not a package";
		return -1;
	}
	p->buf = xmalloc(e->size + 1);
	return 0;
}

static int
peek_data(void *arg, const unsigned char *d, size_t n)
{
	struct peek *p = arg;

	memcpy(p->buf + p->len, d, n);
	p->len += n;
	return 0;
}

static int
peek_end(void *arg)
{
	struct peek *p = arg;

	p->buf[p->len] = 0;
	if (parsemeta(p->buf, p->m, &p->err) < 0)
		return -1;
	p->got = 1;
	return 1;		/* that's all we want */
}

int
package_meta(const char *file, struct meta *m)
{
	struct peek p;
	struct tar t;
	const char *gzerr = NULL;
	int fd;

	memset(&p, 0, sizeof(p));
	memset(&t, 0, sizeof(t));
	p.m = m;
	t.begin = peek_begin;
	t.data = peek_data;
	t.end = peek_end;
	t.arg = &p;
	if ((fd = open(file, O_RDONLY)) < 0) {
		warn("can't open %s: %s", file, strerror(errno));
		return -1;
	}
	gunzip(fd, tar_feed, &t, &gzerr);
	close(fd);
	free(p.buf);
	if (!p.got) {
		warn("%s: %s", file, p.err ? p.err : t.err ? t.err : gzerr ? gzerr :
			"not a package");
		return -1;
	}
	return 0;
}

int
remove_package(const char *name)
{
	struct record r;
	char **dirs, *path, *why;
	int i, nd = 0, ret = 0;

	if (readrecord(name, &r) < 0) {
		warn("%s isn't installed", name);
		return -1;
	}
	if ((why = shells_in_use(&r.m, NULL))) {
		warn("can't remove %s: %s", name, why);
		free(why);
		freerecord(&r);
		return -1;
	}
	dirs = xmalloc(r.n * sizeof(char *) + 1);
	for (i = 0; i < r.n; i++) {
		struct entry *e = &r.e[i];
		char *p = xsprintf("%s/%s", root, e->path);

		if (e->type == 'd') {
			dirs[nd++] = p;
			continue;
		}
		if (remove_entry(&r.m, e, p) < 0)
			ret = -1;
		free(p);
	}
	rmdirs(dirs, nd);
	for (i = 0; i < nd; i++)
		free(dirs[i]);
	free(dirs);
	if (ret == 0) {
		path = xsprintf("%s%s/installed/%s", root, PKGDIR, name);
		unlink(path);
		free(path);
		say("Removed %s %s\n", r.m.name, r.m.version);
		drop_shells(&r.m, NULL);
		drop_boots(&r.m, NULL);
	} else
		warn("%s is only partly removed; its record is kept", name);
	freerecord(&r);
	return ret;
}

int
verify_package(const char *name)
{
	struct record r;
	char **sh;
	int i, bad = 0;

	if (readrecord(name, &r) < 0) {
		warn("%s isn't installed", name);
		return -1;
	}
	for (i = 0; i < r.n; i++) {
		struct entry *e = &r.e[i];
		char *p = xsprintf("%s/%s", root, e->path), link[256], sum[65];
		const char *problem = NULL;
		struct stat st;
		ssize_t n;

		if (lstat(p, &st) < 0)
			problem = "missing";
		else if (e->type == 'f' && metahas(&r.m, "config", e->path))
			;	/* the Mac's owner's to change: it only has to be there */
		else if (e->type == 'd' && !S_ISDIR(st.st_mode))
			problem = "not a directory";
		else if (e->type == 'l' && (!S_ISLNK(st.st_mode) ||
		    (n = readlink(p, link, sizeof(link) - 1)) < 0 ||
		    (link[n] = 0, strcmp(link, e->target))))
			problem = "not the link it was";
		else if (e->type == 'f' && !S_ISREG(st.st_mode))
			problem = "not a file";
		else if (e->type == 'f' && (st.st_size != e->size || hashfile(p, sum) < 0 ||
		    strcmp(sum, e->sha256)))
			problem = "changed";
		else if (e->type == 'f' && (st.st_mode & 07777) != e->mode)
			problem = "permissions changed";
		if (problem) {
			say("%s: /%s: %s\n", name, e->path, problem);
			bad++;
		}
		free(p);
	}
	sh = shells(&r.m);
	for (i = 0; sh[i]; i++)
		if (etcshells(sh[i], 0) != 1) {
			say("%s: %s: not in /etc/shells\n", name, sh[i]);
			bad++;
		}
	freev(sh);
	sh = boots(&r.m);
	for (i = 0; sh[i]; i++)
		if (etcinittab(name, sh[i], 0) != 1) {
			say("%s: %s: not in /etc/inittab\n", name, sh[i]);
			bad++;
		}
	freev(sh);
	freerecord(&r);
	return bad ? -1 : 0;
}
