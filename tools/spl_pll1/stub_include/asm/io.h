/* The register accesses, handed to the test: the addresses are the radio's and are never read here */
#pragma once
#include <linux/types.h>

u32  test_readl(uintptr_t addr);
void test_writel(u32 val, uintptr_t addr);

#define readl(a)                  test_readl((uintptr_t)(a))
#define writel(v, a)              test_writel(v, (uintptr_t)(a))
#define clrsetbits_le32(a, c, s)  writel((readl(a) & ~(u32)(c)) | (s), a)
#define setbits_le32(a, s)        writel(readl(a) | (s), a)
#define clrbits_le32(a, c)        writel(readl(a) & ~(u32)(c), a)
