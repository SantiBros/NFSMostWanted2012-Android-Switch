#pragma once
#include <stddef.h>
struct nl_mallinfo { size_t arena, ordblks, smblks, hblks, hblkhd, usmblks, fsmblks, uordblks, fordblks, keepcost; };
#ifdef __cplusplus
extern "C"
#endif
struct nl_mallinfo nl_mallinfo(void);
#define mallinfo nl_mallinfo
