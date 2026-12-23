#include <assert.h>
#include "sway/stage_director_company_local_receipt.h"
int main(void) {
	struct sd_company_local_receipt r = {0};
	assert(!sd_company_local_receipt_take(&r, 2, 3, 5, 7, 10));
	assert(!sd_company_local_receipt_issue(&r, 0, 2, 3, 5, 7, 10));
	assert(!sd_company_local_receipt_issue(&r, 1, 2, 2, 5, 7, 10));
	assert(sd_company_local_receipt_issue(&r, 1, 2, 3, 5, 7, 10));
	assert(!sd_company_local_receipt_issue(&r, 1, 2, 3, 5, 7, 11));
	assert(sd_company_local_receipt_take(&r, 2, 3, 5, 7, 3009) == 1);
	assert(!sd_company_local_receipt_take(&r, 2, 3, 5, 7, 11));
	for (int i = 0; i < 6; i++) {
		assert(sd_company_local_receipt_issue(&r, 1, 2, 3, 5, 7, 10));
		assert(!sd_company_local_receipt_take(&r,
			i == 0 ? 99 : 2, i == 1 ? 99 : 3, i == 2 ? 99 : 5,
			i == 3 ? 99 : 7, i == 4 ? 9 : i == 5 ? 3010 : 11));
		assert(!sd_company_local_receipt_take(&r, 2, 3, 5, 7, 11));
	}
	assert(sd_company_local_receipt_issue(&r, 1, 2, 3, 5, 7, 10));
	sd_company_local_receipt_clear(&r); /* owner Close / destroy callback */
	assert(!sd_company_local_receipt_take(&r, 2, 3, 5, 7, 11));
	assert(sd_company_local_receipt_issue(&r, 1, 2, 3, 5, 7, 12));
	assert(sd_company_local_receipt_take(&r, 2, 3, 5, 7, 12) == 9);
	r.last_generation = UINT64_MAX;
	assert(!sd_company_local_receipt_issue(&r, 1, 2, 3, 5, 7, 12));
}
