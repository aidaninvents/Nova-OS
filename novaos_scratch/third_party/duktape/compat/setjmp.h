#ifndef _NOVA_DUK_SETJMP_H
#define _NOVA_DUK_SETJMP_H
#include <stdint.h>
typedef uint64_t jmp_buf[8];
int  nova_setjmp(jmp_buf env) __attribute__((returns_twice));
void nova_longjmp(jmp_buf env, int val) __attribute__((noreturn));
#define setjmp(e) nova_setjmp(e)
#define longjmp(e, v) nova_longjmp((e), (v))
#endif
