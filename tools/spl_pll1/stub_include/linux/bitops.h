#pragma once
#define BIT(n)         (1u << (n))
#define GENMASK(h, l)  ((~0u << (l)) & (~0u >> (31 - (h))))
