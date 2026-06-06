#ifndef PLATFORM_CONFIG_HPP
#define PLATFORM_CONFIG_HPP

namespace platform {

struct Config {
	const char *wpa_ctrl_dir = "/var/run/wpa_supplicant/";
	const char *wpa_conf_path = "/tmp/wpa_supplicant.conf";
	const char *wpa_log_path = "/tmp/wpa_default.log";
	const char *wpa_ctrl_interface_dir = "/var/run/wpa_supplicant";
	const char *debugfs_ieee80211 = "/sys/kernel/debug/ieee80211/";
	const char *debugfs_brcmfmac = "/sys/kernel/debug/brcmfmac/";
	const char *spectral_log_dir = "/var/log/";
	const char *usbmisc_sys_path = "/sys/class/usbmisc/";
	const char *qmicli_bin = "qmicli";
};

} // namespace platform

#endif
