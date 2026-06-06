#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "../../../inc/platform/platform_services.hpp"
#include "../../../inc/debug.h"
#include "../../wifi/wifi_hal.h"

namespace platform {

namespace {

const char *wifi_driver_subdir(enum wifi_driver_version drv_version)
{
	static const char *base_dir[] = {"ath9k", "ath10k", "ath11k", "", ""};
	return base_dir[drv_version];
}

} // namespace

class DebugFsLinux : public IDebugFs {
public:
	DebugFsLinux(const Config &config, IShellCommand *shell)
		: config_(config), shell_(shell) {}

	int init(struct wifi_softc *sc, int index) override
	{
		struct stat st;

		if (detectDriver(sc, index) < 0)
			goto exit;

		char phyname[RADIO_PHYNAME_SIZE];
		strncpy(phyname, sc->nl_ctx.phyname[index], sizeof(phyname) - 1);
		phyname[sizeof(phyname) - 1] = '\0';
		snprintf(sc->nl_ctx.debugfs_root[index], RADIO_DEBUGFS_DIRSIZE,
			 "%s%s%s%s%s%s", config_.debugfs_ieee80211, "phy", phyname, "/",
			 wifi_driver_subdir(sc->nl_ctx.drv_version[index]), "/");
		if (stat(sc->nl_ctx.debugfs_root[index], &st))
			goto exit;

		return 0;

exit:
		sc->nl_ctx.debugfs_root[index][0] = '\0';
		return -EACCES;
	}

	int read(struct wifi_softc *sc, const char *filename, char *buf, int buf_size,
		 int index) override
	{
		FILE *file = openFile(sc, filename, "r", index);
		if (!file)
			return -1;

		const size_t n_read = fread(buf, 1, buf_size - 1, file);
		buf[n_read] = '\0';
		fclose(file);
		return 0;
	}

	int write(struct wifi_softc *sc, const char *filename, const char *cmd, int index) override
	{
		FILE *file = openFile(sc, filename, "w", index);
		if (!file)
			return -1;

		const size_t cmd_len = strlen(cmd);
		const size_t written = fwrite(cmd, 1, cmd_len, file);
		if (written != cmd_len)
			hal_err(HAL_DBG_WIFI, "debugfs write size mismatch\n");

		fflush(file);
		fclose(file);
		return 0;
	}

	int search(struct wifi_softc *sc, const char *filename, const char *substring,
		   int index) override
	{
		FILE *file = openFile(sc, filename, "r", index);
		if (!file)
			return -1;

		size_t n = 0;
		char *line = nullptr;
		int matched = 0;

		while (getline(&line, &n, file) >= 0) {
			matched = (strstr(line, substring) != nullptr);
			if (matched)
				break;
		}

		free(line);
		fclose(file);
		return matched;
	}

	int captureSpectralScan(struct wifi_softc *sc, int index) override
	{
		char filename[64];
		char cmd[256];
		time_t rawtime;
		struct tm *timeinfo;
		int ret = 0;

		time(&rawtime);
		timeinfo = localtime(&rawtime);
		strftime(filename, sizeof(filename), "spectral_data_%s", timeinfo);

		char output_path[128];
		snprintf(output_path, sizeof(output_path), "%s%s", config_.spectral_log_dir,
			 filename);

		if (sc->nl_ctx.drv_version[index] == WIFI_DRIVER_ATH9K) {
			ret = write(sc, "spectral_scan_ctl", "chanscan", index);
			if (ret)
				return ret;
			wifi_hal_trigger_scan(sc, index);
			sleep(2);
			ret = write(sc, "spectral_scan_ctl", "disable", index);
			if (ret)
				return ret;
			snprintf(cmd, sizeof(cmd),
				 "cat %s%s%s%s%s > %s", config_.debugfs_ieee80211, "phy",
				 sc->nl_ctx.phyname[index], "/ath9k/spectral_scan0", "", output_path);
		} else if (sc->nl_ctx.drv_version[index] == WIFI_DRIVER_ATH10K) {
			ret = write(sc, "spectral_scan_ctl", "background", index);
			if (ret)
				return ret;
			ret = write(sc, "spectral_scan_ctl", "trigger", index);
			if (ret)
				return ret;
			wifi_hal_trigger_scan(sc, index);
			sleep(2);
			ret = write(sc, "spectral_scan_ctl", "disable", index);
			if (ret)
				return ret;
			snprintf(cmd, sizeof(cmd),
				 "cat %s%s%s%s%s > %s", config_.debugfs_ieee80211, "phy",
				 sc->nl_ctx.phyname[index], "/ath10k/spectral_scan0", "", output_path);
		} else {
			return -ENOTSUP;
		}

		char resp[16] = {0};
		return shell_ ? shell_->run(cmd, resp, sizeof(resp)) : -1;
	}

private:
	FILE *openFile(struct wifi_softc *sc, const char *filename, const char *mode,
		       int index)
	{
		char path[1024];
		snprintf(path, sizeof(path), "%s/%s", sc->nl_ctx.debugfs_root[index],
			 filename);
		return fopen(path, mode);
	}

	int detectDriver(struct wifi_softc *sc, int index)
	{
		struct stat stats;
		char dir[64];

		snprintf(dir, sizeof(dir), "%s%s%s%s", config_.debugfs_ieee80211, "phy",
			 sc->nl_ctx.phyname[index], "/ath9k/");
		if (!stat(dir, &stats) && S_ISDIR(stats.st_mode)) {
			sc->nl_ctx.drv_version[index] = WIFI_DRIVER_ATH9K;
			return 0;
		}

		snprintf(dir, sizeof(dir), "%s%s%s%s", config_.debugfs_ieee80211, "phy",
			 sc->nl_ctx.phyname[index], "/ath10k/");
		if (!stat(dir, &stats) && S_ISDIR(stats.st_mode)) {
			sc->nl_ctx.drv_version[index] = WIFI_DRIVER_ATH10K;
			return 0;
		}

		snprintf(dir, sizeof(dir), "%s%s%s%s", config_.debugfs_ieee80211, "phy",
			 sc->nl_ctx.phyname[index], "/ath11k/");
		if (!stat(dir, &stats) && S_ISDIR(stats.st_mode)) {
			sc->nl_ctx.drv_version[index] = WIFI_DRIVER_ATH11K;
			return 0;
		}

		snprintf(dir, sizeof(dir), "%s", config_.debugfs_brcmfmac);
		if (!stat(dir, &stats) && S_ISDIR(stats.st_mode)) {
			sc->nl_ctx.drv_version[index] = WIFI_DRIVER_BRCM_FMAC;
			return 0;
		}

		return -1;
	}

	Config config_;
	IShellCommand *shell_;
};

std::unique_ptr<IDebugFs> create_debugfs_linux(const Config &config, IShellCommand *shell)
{
	return std::make_unique<DebugFsLinux>(config, shell);
}

} // namespace platform
