/*
 * termcap(3): libtermcap.a's, ours, which reads A/UX 3's /etc/termcap. Link with
 * -ltermcap.
 */
#ifndef _TERMCAP_H
#define _TERMCAP_H

extern char PC;		/* what tputs pads with */
extern char *BC;	/* the "bc" capability, if the program sets it, for tgoto */
extern char *UP;	/* the "up" capability, likewise */
extern short ospeed;	/* the terminal's speed, a B constant of termio.h, for tputs */

int tgetent(char *buf, const char *name);
int tgetflag(const char *id);
int tgetnum(const char *id);
char *tgetstr(const char *id, char **area);
char *tgoto(const char *cm, int col, int line);
int tputs(const char *s, int lines, int (*out)(int));

#endif
