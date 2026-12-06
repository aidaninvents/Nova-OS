#ifndef _NOVA_QJS_ERRNO_H
#define _NOVA_QJS_ERRNO_H
int *__errno_location(void);
#define errno (*__errno_location())
#define EINVAL 22
#define ERANGE 34
#define ENOMEM 12
#endif
