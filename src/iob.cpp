#include <stdio.h>

#ifdef _M_X64
// bin\x64 libpng was built against the pre-2015 CRT, where stderr was &__iob_func()[2]
// with a 48-byte FILE. It only ever asks for stderr, so return a base that makes
// that offset land on the real one.
extern "C" FILE * __cdecl __iob_func(void) { return (FILE *)((char *)stderr - 2 * 48); }
#endif