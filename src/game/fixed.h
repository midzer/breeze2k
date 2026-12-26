/* 16.16 fixed point. */
#ifndef BREEZE_FIXED_H
#define BREEZE_FIXED_H

#include <stdint.h>

typedef int32_t Fixed;
#define FIXED(n) ((Fixed)((n) * 65536))
static inline int whole(Fixed f) { return f >> 16; } /* rounds down, as the original did */

#endif
