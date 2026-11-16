/* Host-test stub of Harmony SYS_TIME. */
#ifndef SYS_TIME_H
#define SYS_TIME_H

#include <stdint.h>

uint32_t SYS_TIME_GetMilliseconds(void);
void     Mock_SysTimeSetMs(uint32_t ms);

#endif /* SYS_TIME_H */
