#include <cerrno>
#include <cstdio>
#include <cstring>

#include "../../inc/radio_hal.h"
#include "wifi_hal.h"
#include "debug.h"

static platform::IDebugFs *wifi_debugfs_backend(struct wifi_softc *sc)
{
	if (!sc || !sc->platform_svc || !sc->platform_svc->debugfs)
		return nullptr;
	return sc->platform_svc->debugfs.get();
}

int wifi_debugfs_init(struct wifi_softc *sc, int index)
{
	platform::IDebugFs *debugfs = wifi_debugfs_backend(sc);
	if (!debugfs)
		return -EACCES;
	return debugfs->init(sc, index);
}

int wifi_debugfs_read(struct wifi_softc *sc, const char *filename, char *buf,
		      int buf_size, int index)
{
	platform::IDebugFs *debugfs = wifi_debugfs_backend(sc);
	if (!debugfs)
		return -1;
	return debugfs->read(sc, filename, buf, buf_size, index);
}

int wifi_debugfs_write(struct wifi_softc *sc, const char *filename, const char *cmd,
		       int index)
{
	platform::IDebugFs *debugfs = wifi_debugfs_backend(sc);
	if (!debugfs)
		return -1;
	return debugfs->write(sc, filename, cmd, index);
}

int wifi_debugfs_search(struct wifi_softc *sc, const char *filename,
			const char *substring, int index)
{
	platform::IDebugFs *debugfs = wifi_debugfs_backend(sc);
	if (!debugfs)
		return -1;
	return debugfs->search(sc, filename, substring, index);
}

int wifi_get_fw_stats(struct wifi_softc *sc, char *buf, int buf_size, int index)
{
	return wifi_debugfs_read(sc, "fw_stats", buf, buf_size, index);
}

int wifi_capture_spectral_scan(struct wifi_softc *sc, int index)
{
	platform::IDebugFs *debugfs = wifi_debugfs_backend(sc);
	if (!debugfs)
		return -ENOTSUP;
	return debugfs->captureSpectralScan(sc, index);
}
