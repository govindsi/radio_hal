#include <unistd.h>
#include <cstdint>
#include <cerrno>
#include <memory>
#include "debug.h"
#include "radio_hal.h"
#include "radio_hal_factory.hpp"
#include "iradio_hal.hpp"
#include "platform/platform_services.hpp"
#include "wifi_hal.h"
#include "wifi_hal_private.h"

int wifi_hal_get_hal_version(char *version)
{
	snprintf(version, 32, "%d.%d", WIFI_RADIO_HAL_MAJOR_VERSION, WIFI_RADIO_HAL_MINOR_VERSION);

	return 0;
}

int wifi_hal_get_iface_name(struct radio_context *ctx, char *name, int radio_index)
{
	struct wifi_softc *sc = radio_wifi_softc(ctx);

	memcpy(name, sc->nl_ctx.ifname[radio_index], RADIO_IFNAME_SIZE);

	return 0;
}
int wifi_hal_get_txrate (struct radio_context *ctx, int radio_index)
{
	struct wifi_softc *sc = radio_wifi_softc(ctx);

	wifi_hal_get_interface(&sc->nl_ctx);
	wifi_hal_get_stainfo(&sc->nl_ctx, radio_index);

	return sc->txrate[radio_index];
}

int wifi_hal_get_rxrate (struct radio_context *ctx, int radio_index)
{
	struct wifi_softc *sc = radio_wifi_softc(ctx);

	wifi_hal_get_interface(&sc->nl_ctx);
	wifi_hal_get_stainfo(&sc->nl_ctx, radio_index);

	return sc->rxrate[radio_index];
}
int wifi_hal_get_fw_stats(struct radio_context *ctx, char *buf, int buf_size, int index)
{
	int ret;
	struct wifi_softc *sc = radio_wifi_softc(ctx);
	ret = wifi_get_fw_stats(sc, buf, buf_size, index);
	if (ret)
		return -1;

	return 0;
}


int wifi_hal_capture_spectral_scan(struct radio_context *ctx, int index)
{
	int ret;
	struct wifi_softc *sc = radio_wifi_softc(ctx);

	ret = wifi_capture_spectral_scan(sc, index);
	if (ret)
		return -1;

	return 0;
}
/* To Do: Check connection state */
int wifi_hal_get_rssi (struct radio_context *ctx, int radio_index)
{
	struct wifi_softc *sc = radio_wifi_softc(ctx);

	wifi_hal_get_interface(&sc->nl_ctx);
	wifi_hal_get_stainfo(&sc->nl_ctx, radio_index);

	return sc->signal[radio_index];
}

int wifi_hal_get_no_of_radio(struct radio_context *ctx, unsigned long *no, enum radio_type type)
{
	struct wifi_softc *wsc = radio_wifi_softc(ctx);

	switch(type) {
		case RADIO_WIFI:
			*no = wsc->radio_amount;
			break;
		case RADIO_MODEM:
		case RADIO_15_4:
		case RADIO_BT:
		default:
			return -1;
	}
	return 0;
}

class WifiHalImpl : public IWifiHal {
public:
	int open(radio_context *ctx, radio_type type) override
	{
		return wifi_hal_open(ctx, type);
	}

	int close(radio_context *ctx, radio_type type) override
	{
		return wifi_hal_close(ctx, type);
	}

	void eventLoop(radio_context *ctx) override
	{
		wifi_events(ctx);
	}

	int getHalVersion(char *version) override
	{
		return wifi_hal_get_hal_version(version);
	}

	int getNoOfRadio(radio_context *ctx, unsigned long *no, radio_type type) override
	{
		return wifi_hal_get_no_of_radio(ctx, no, type);
	}

	int getIfaceName(radio_context *ctx, char *name, int radio_index) override
	{
		return wifi_hal_get_iface_name(ctx, name, radio_index);
	}

	int getMacAddress(radio_context *ctx, char *mac_addr, int radio_index) override
	{
		return wifi_hal_get_mac_addr(ctx, mac_addr, radio_index);
	}

	int getRssi(radio_context *ctx, int radio_index) override
	{
		return wifi_hal_get_rssi(ctx, radio_index);
	}

	int getTxRate(radio_context *ctx, int radio_index) override
	{
		return wifi_hal_get_txrate(ctx, radio_index);
	}

	int getRxRate(radio_context *ctx, int radio_index) override
	{
		return wifi_hal_get_rxrate(ctx, radio_index);
	}

	int getScanResults(radio_context *ctx, char *results, int index) override
	{
		return wifi_hal_get_scan_results(ctx, results, index);
	}

	int connectAp(radio_context *ctx, int index) override
	{
		return wifi_hal_connect_ap(ctx, index);
	}

	int createAp(radio_context *ctx, int index) override
	{
		return wifi_hal_create_ap(ctx, index);
	}

	int joinMesh(radio_context *ctx, int index) override
	{
		return wifi_hal_join_mesh(ctx, index);
	}

	int getFwStats(radio_context *ctx, char *buf, int buf_size, int radio_index) override
	{
		return wifi_hal_get_fw_stats(ctx, buf, buf_size, radio_index);
	}

	int captureSpectralData(radio_context *ctx, int radio_index) override
	{
		return wifi_hal_capture_spectral_scan(ctx, radio_index);
	}
};

struct radio_context*  wifi_hal_attach()
{
	std::unique_ptr<radio_context> ctx = std::make_unique<radio_context>();
	std::unique_ptr<wifi_softc> sc = std::make_unique<wifi_softc>();
	wifi_softc *sc_ptr = sc.get();
	int err = 0;

	ctx->type = RADIO_WIFI;
	ctx->cmn.type = RADIO_WIFI;
	ctx->platform = platform::create_services();
	sc_ptr->platform_svc = ctx->platform.get();

	for (int i = 0; i < WIFI_RADIO_MAX; i++) {
		sc_ptr->nl_ctx.ifname[i][0] = '\0';
		sc_ptr->nl_ctx.ifindex[i] = -1;
		sc_ptr->nl_ctx.debugfs_root[i][0] = '\0';
	}

	err = wifi_hal_nl80211_attach(sc_ptr);
	if (err) {
		hal_err(HAL_DBG_WIFI, "failed to attach with nl80211\n");
		return nullptr;
	}

	err = wifi_hal_register_nl_cb(sc_ptr);
	if (err) {
		hal_err(HAL_DBG_WIFI, "failed to register nl80211 callback\n");
		wifi_hal_nl80211_dettach(sc_ptr);
		return nullptr;
	}

	ctx->wifi_private = std::move(sc);
	ctx->hal = std::make_unique<WifiHalImpl>();
	hal_info(HAL_DBG_WIFI, "WiFi HAL attach completed\n");

	return ctx.release();
}

int wifi_hal_dettach(struct radio_context *ctx)
{
	if (!ctx)
		return -1;

	if (wifi_softc *sc = radio_wifi_softc(ctx))
		wifi_hal_nl80211_dettach(sc);

	delete ctx;

	hal_info(HAL_DBG_WIFI, "WiFi HAL detach completed\n");
	return 0;
}

namespace {

struct WifiHalRegistrar {
	WifiHalRegistrar()
	{
		radio_hal_register(RADIO_WIFI, {wifi_hal_attach, wifi_hal_dettach});
	}
};

WifiHalRegistrar wifi_hal_registrar;

} // namespace
