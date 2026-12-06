#ifndef _NOVA_QJS_FENV_H
#define _NOVA_QJS_FENV_H
#define FE_TONEAREST  0x0000
#define FE_DOWNWARD   0x0400
#define FE_UPWARD     0x0800
#define FE_TOWARDZERO 0x0c00
static inline int fesetround(int r) { (void)r; return 0; }
static inline int fegetround(void) { return FE_TONEAREST; }
#endif
