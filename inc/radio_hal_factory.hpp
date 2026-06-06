#ifndef RADIO_HAL_FACTORY_HPP
#define RADIO_HAL_FACTORY_HPP

#include "radio_hal.h"

struct RadioHalOps {
	radio_context *(*attach)();
	int (*detach)(radio_context *ctx);
};

void radio_hal_register(radio_type type, RadioHalOps ops);
const RadioHalOps *radio_hal_lookup(radio_type type);
bool radio_hal_is_registered(radio_type type);

#endif
