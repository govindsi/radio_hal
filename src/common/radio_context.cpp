#include "radio_hal.h"
#include "radio_hal_yaml.h"
#include "wifi_hal.h"
#include "modem_hal.h"

radio_context::radio_context() : cmn{}, type(RADIO_WIFI) {}

radio_context::~radio_context() = default;

wifi_softc *radio_wifi_softc(radio_context *ctx)
{
	return ctx ? ctx->wifi_private.get() : nullptr;
}

const wifi_softc *radio_wifi_softc(const radio_context *ctx)
{
	return ctx ? ctx->wifi_private.get() : nullptr;
}

wifi_config *radio_wifi_config(radio_context *ctx, int index)
{
	if (!ctx || index < 0 || index >= RADIO_MAX_AMOUNT)
		return nullptr;
	return ctx->wifi_configs[index].get();
}

modem_softc *radio_modem_softc(radio_context *ctx)
{
	return ctx ? ctx->modem_private.get() : nullptr;
}

modem_config *radio_modem_config(radio_context *ctx)
{
	return ctx ? ctx->modem_cfg.get() : nullptr;
}

bt_config *radio_bt_config(radio_context *ctx)
{
	return ctx ? ctx->bt_cfg.get() : nullptr;
}

z_config *radio_z_config(radio_context *ctx)
{
	return ctx ? ctx->z_cfg.get() : nullptr;
}

IRadioHal *radio_hal_iface(radio_context *ctx)
{
	return ctx ? ctx->hal.get() : nullptr;
}

IWifiHal *radio_wifi_hal(radio_context *ctx)
{
	return dynamic_cast<IWifiHal *>(radio_hal_iface(ctx));
}

IModemHal *radio_modem_hal(radio_context *ctx)
{
	return dynamic_cast<IModemHal *>(radio_hal_iface(ctx));
}

platform::Services *radio_platform_services(radio_context *ctx)
{
	return ctx ? ctx->platform.get() : nullptr;
}

const platform::Config &radio_platform_config(radio_context *ctx)
{
	static const platform::Config default_config;
	return ctx && ctx->platform ? ctx->platform->config : default_config;
}
