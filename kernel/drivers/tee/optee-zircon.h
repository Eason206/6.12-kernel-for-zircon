/* SPDX-License-Identifier: GPL-2.0-only */
/* MT6886 policy applied only after OP-TEE UID, revision and feature checks. */
#ifndef ZIRCON_OPTEE_POLICY_H
#define ZIRCON_OPTEE_POLICY_H

#define MITEE_RPC_SHM_GLOBAL 2

static inline bool zircon_reserved_pool(bool mitee, bool reserved)
{
	return mitee && reserved;
}

/* Exclusive end. Reject wraparound and partial pages before any mapping. */
static inline bool zircon_pool_range(unsigned long start, unsigned long bytes,
				    unsigned long page, unsigned long *lo,
				    unsigned long *hi)
{
	unsigned long mask = page - 1;

	if (!page || (page & mask) || !start || !bytes ||
	    start > ~0UL - bytes || start > ~0UL - mask)
		return false;
	*lo = (start + mask) & ~mask;
	*hi = (start + bytes) & ~mask;
	return *hi > *lo && (*hi - *lo) / page >= 2;
}

static inline bool zircon_global_request(bool mitee, bool reserved,
					 unsigned long size, unsigned long pool_size)
{
	return mitee && reserved && size && size <= pool_size;
}
#endif
