// SPDX-License-Identifier: GPL-2.0-only
/* Native tests of the same selection and range checks used by smc_abi.c. */
#include <assert.h>
#include <stdbool.h>
#include <limits.h>
#include <stdio.h>
#include "../kernel/drivers/tee/optee-zircon.h"

int main(void)
{
	unsigned long lo, hi;
	const unsigned long p = 4096;

	assert(MITEE_RPC_SHM_GLOBAL == 2);
	assert(!zircon_reserved_pool(false, false));
	assert(!zircon_reserved_pool(false, true));
	assert(!zircon_reserved_pool(true, false));
	assert(zircon_reserved_pool(true, true));
	assert(!zircon_pool_range(0, 2*p, p, &lo, &hi));
	assert(!zircon_pool_range(p, 0, p, &lo, &hi));
	assert(!zircon_pool_range(p, 2*p, 0, &lo, &hi));
	assert(!zircon_pool_range(p, 2*p, 123, &lo, &hi));
	assert(!zircon_pool_range(ULONG_MAX-1, p, p, &lo, &hi));
	assert(!zircon_pool_range(ULONG_MAX-p+1, p, p, &lo, &hi));
	assert(!zircon_pool_range(p+1, 2*p, p, &lo, &hi));
	assert(zircon_pool_range(p, 2*p, p, &lo, &hi));
	assert(lo == p && hi == 3*p);
	assert(zircon_pool_range(p+1, 4*p, p, &lo, &hi));
	assert(lo == 2*p && hi == 5*p);
	assert(!zircon_global_request(false, true, p, 2*p));
	assert(!zircon_global_request(true, false, p, 2*p));
	assert(!zircon_global_request(true, true, 0, 2*p));
	assert(!zircon_global_request(true, true, 2*p+1, 2*p));
	assert(zircon_global_request(true, true, p, 2*p));
	puts("PASS: MiTEE pool selection, alignment, overflow, global request bounds");
	return 0;
}
