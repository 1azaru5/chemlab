/* Only in a portable build. The static C++ library was compiled against a newer glibc and asks for
   these two. Defined here, they are not looked for on the system. Neither leaves the extension. */
#undef _GNU_SOURCE
#include <stdlib.h>

/* 0 means that the program may have several threads, which is always a safe answer. */
char __libc_single_threaded = 0;

/* The version for C23 also reads binary numbers such as 0b101. The C++ library uses it only for its
   own settings. */
unsigned long __isoc23_strtoul(const char *text, char **end, int base) {
    return strtoul(text, end, base);
}
