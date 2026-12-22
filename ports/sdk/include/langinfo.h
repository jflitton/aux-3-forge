/* What nl_langinfo says of the C locale, the only one libaux has. */
#ifndef _LANGINFO_H
#define _LANGINFO_H

typedef int nl_item;

#define CODESET		1
#define RADIXCHAR	2
#define THOUSEP		3

char *nl_langinfo(nl_item item);

#endif
