/* What clock_sun6i.c takes from U-Boot's common.h. puts() is the test's */
#pragma once
#include <linux/kconfig.h>
#include <linux/types.h>
#include <asm/arch/cpu.h>

void test_puts(const char *s);
#define puts test_puts
