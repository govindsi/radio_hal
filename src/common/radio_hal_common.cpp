#include "radio_hal.h"
#include "radio_hal_factory.hpp"
#include "debug.h"

struct radio_context* radio_hal_attach(enum radio_type type)
{
	const RadioHalOps *ops = radio_hal_lookup(type);

	if (!ops) {
		hal_err(HAL_DBG_COMMON, "radio %d not supported\n", type);
		return nullptr;
	}

	return ops->attach();
}

int radio_hal_dettach(struct radio_context *ctx, enum radio_type type)
{
	const RadioHalOps *ops = radio_hal_lookup(type);

	if (!ops || !ops->detach) {
		hal_err(HAL_DBG_COMMON, "radio %d not supported\n", type);
		return -1;
	}

	return ops->detach(ctx);
}
