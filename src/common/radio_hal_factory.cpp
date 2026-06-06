#include "radio_hal_factory.hpp"

namespace {

RadioHalOps registry[RADIO_MAX] = {};

} // namespace

void radio_hal_register(radio_type type, RadioHalOps ops)
{
	if (type >= 0 && type < RADIO_MAX)
		registry[type] = ops;
}

const RadioHalOps *radio_hal_lookup(radio_type type)
{
	if (type < 0 || type >= RADIO_MAX || !registry[type].attach)
		return nullptr;
	return &registry[type];
}

bool radio_hal_is_registered(radio_type type)
{
	return radio_hal_lookup(type) != nullptr;
}
