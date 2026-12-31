/* Host test shim of src/util.h: the clock */
#pragma once
#include <stdint.h>
uint64_t get_time(void);
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
