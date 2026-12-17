#ifndef SD_COMPANY_LOCAL_RECEIPT_H
#define SD_COMPANY_LOCAL_RECEIPT_H
#include <stdbool.h>
#include <stdint.h>

/* Internal provenance. None of these values comes from a wire request.
 * The owner observes seat destruction and host lifetime; this never
 * dereferences a native object or grants scene or input authority. */
struct sd_company_local_receipt {
	uintptr_t seat, role, surface;
	uint64_t epoch, revision, last_generation, issued_ms;
};
static inline void sd_company_local_receipt_clear(
		struct sd_company_local_receipt *r) {
	uint64_t generation = r->last_generation;
	*r = (struct sd_company_local_receipt) { .last_generation = generation };
}
static inline bool sd_company_local_receipt_issue(
		struct sd_company_local_receipt *r, uintptr_t seat, uintptr_t role,
		uintptr_t surface, uint64_t epoch, uint64_t rev, uint64_t now) {
	if (!seat || !role || !surface || role == surface || !epoch || !rev ||
			!now || r->seat || r->last_generation == UINT64_MAX) return false;
	*r = (struct sd_company_local_receipt) { seat, role, surface, epoch, rev,
		r->last_generation + 1, now };
	return true;
}
static inline uint64_t sd_company_local_receipt_take(
		struct sd_company_local_receipt *r, uintptr_t role, uintptr_t surface,
		uint64_t epoch, uint64_t rev, uint64_t now) {
	const bool exact = r->seat && role == r->role && surface == r->surface &&
		epoch == r->epoch && rev == r->revision && now >= r->issued_ms &&
		now - r->issued_ms < 3000;
	const uint64_t result = exact ? r->last_generation : 0;
	/* Even a failed attempt from the exact bound client spends the choice. */
	sd_company_local_receipt_clear(r);
	return result;
}
#endif
