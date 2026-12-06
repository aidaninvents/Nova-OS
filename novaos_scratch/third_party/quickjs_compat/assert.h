#ifndef _NOVA_QJS_ASSERT_H
#define _NOVA_QJS_ASSERT_H
void abort(void) __attribute__((noreturn));
#define assert(cond) do { if (!(cond)) abort(); } while (0)
#endif
