#ifndef __RADIO_HAL_H__
#define __RADIO_HAL_H__

#include <sys/msg.h>

#ifdef __cplusplus
#include <array>
#include <memory>
#endif

#define RADIO_IFNAME_SIZE 16
#define RADIO_PHYNAME_SIZE 8
#define RADIO_HAL_VERSION_SIZE 32
#define RADIO_MACADDR_SIZE 18
#define RADIO_MAX_AMOUNT 2           // max amount of wifis supported

// this is used currently others than wi-fi.
// Wifi radio amount is defined with WIFI_RADIO_MAX in wifi_hal.h
#define RADIO_ONE_RADIO_SUPPORT 1      // constant 1=one radio

enum radio_state {
	RADIO_IDLE_STATE,
	RADIO_SLEEP_STATE,
	RADIO_ACTIVE_STATE,
	RADIO_STOP_STATE,
	RADIO_MAX_STATE,
};

enum radio_type {
	RADIO_WIFI,
	RADIO_BT,
	RADIO_15_4,
	RADIO_MODEM,
	RADIO_MAX,  /* Don't remove */
};

enum radio_feature {
	RADIO_FEATURE_INFRA,
	RADIO_FEATURE_MESH,
	RADIO_FEATURE_ADHOC,
	RADIO_FEATURE_P2P,
	RADIO_FEATURE_STATS,
	RADIO_FEATURE_RADIO_MEASUREMENT,
	RADIO_FEATURE_CSI_CAPTURE,
	RADIO_FEATURE_MAX,
};

enum radio_freq_band {
	RADIO_2_4_BAND = 1 << 0,
	RADIO_5_0_BAND = 1 << 1,
	RADIO_6_0_BAND = 1 << 2,
};

typedef enum {
	RADIO_CHAN_WIDTH_20	= 0,
	RADIO_CHAN_WIDTH_40	= 1,
	RADIO_CHAN_WIDTH_80	= 2,
	RADIO_CHAN_WIDTH_160   = 3,
	RADIO_CHAN_WIDTH_80P80 = 4,
	RADIO_CHAN_WIDTH_5	 = 5,
	RADIO_CHAN_WIDTH_10	= 6,
	RADIO_CHAN_WIDTH_INVALID = -1
} radio_channel_width;

typedef struct {
    char iface_name[RADIO_IFNAME_SIZE + 1];
    int channel;
} radio_iface_info;

__attribute__((unused)) struct {
    radio_channel_width width;
    int center_frequency0;
    int center_frequency1;
    int primary_frequency;
} radio_channel_spec;

typedef struct radio_generic_func {
	int (*open)(struct radio_context *ctx, enum radio_type type);
	int (*close)(struct radio_context *ctx, enum radio_type type);
	int (*radio_get_hal_version)(char *version);
	int (* radio_initialize) (struct radio_context *ctx);
	int (* radio_wait_for_driver_ready) (struct radio_context *ctx);
	void (* radio_cleanup) (struct radio_context *ctx);
	void (*radio_event_loop)(struct radio_context *ctx);
	int (*radio_create_config)(void);
	int (*radio_enable) (struct radio_context *ctx, int radio_index, unsigned char  enable);
	int (*get_no_of_radio)(struct radio_context *ctx, unsigned long *no, enum radio_type type);
	int (* radio_get_iface_name) (struct radio_context *ctx, char *name, int radio_index);
	enum radio_freq_band (*radio_get_supported_freq_band) (struct radio_context *ctx, int radio_index);
	int (*radio_get_status) (struct radio_context *ctx, int radio_index);
	int (* radio_get_feature_status) (struct radio_context *ctx, enum radio_feature);
	int (* radio_get_supported_channels)(struct radio_context *ctx, struct radio_channel_spec *ch_list, int *no_ch);
	int (* radio_get_operating_channel) (struct radio_context *ctx, int radio_index);
	int (* radio_get_mac_address) (struct radio_context *ctx, char *mac_addr, int radio_index);
	int (* radio_get_rssi) (struct radio_context *ctx, int radio_index);
	int (* radio_get_txrate) (struct radio_context *ctx, int radio_index);
	int (* radio_get_rxrate) (struct radio_context *ctx, int radio_index);
	int (* radio_get_scan_results)(struct radio_context *ctx, char *results, int index);
	int (*radio_connect_ap)(struct radio_context *ctx, int index);
	int (*radio_create_ap)(struct radio_context *ctx, int index);
	int (*radio_join_mesh)(struct radio_context *ctx, int index);
	int (*radio_connect)(struct radio_context *ctx);
	int (*radio_get_fw_stats)(struct radio_context *ctx, char *buf, int buf_size, int radio_index);
	int (*radio_capture_spectral_data)(struct radio_context *ctx, int radio_index);
} radio_gen_func_t;

struct radio_common {
	char radio_name[RADIO_IFNAME_SIZE];
	enum radio_type type;
	char hal_version[RADIO_HAL_VERSION_SIZE];
	unsigned char mac_addr[RADIO_MACADDR_SIZE];
	struct radio_generic_func *rd_func;
};

#ifdef __cplusplus

struct wifi_softc;
struct modem_softc;
struct wifi_config;
struct modem_config;
struct bt_config;
struct z_config;

struct radio_context {
	struct radio_common cmn;
	enum radio_type type;
	std::unique_ptr<wifi_softc> wifi_private;
	std::unique_ptr<modem_softc> modem_private;
	std::array<std::unique_ptr<wifi_config>, RADIO_MAX_AMOUNT> wifi_configs;
	std::unique_ptr<modem_config> modem_cfg;
	std::unique_ptr<bt_config> bt_cfg;
	std::unique_ptr<z_config> z_cfg;

	radio_context();
	~radio_context();
	radio_context(const radio_context &) = delete;
	radio_context &operator=(const radio_context &) = delete;
};

wifi_softc *radio_wifi_softc(radio_context *ctx);
const wifi_softc *radio_wifi_softc(const radio_context *ctx);
wifi_config *radio_wifi_config(radio_context *ctx, int index);
modem_softc *radio_modem_softc(radio_context *ctx);
modem_config *radio_modem_config(radio_context *ctx);
bt_config *radio_bt_config(radio_context *ctx);
z_config *radio_z_config(radio_context *ctx);

#else

struct radio_context;

#endif

// structure for message queue and messaging
struct radio_hal_msg_buffer {
	long mtype;  // as receiver 0x80000000 or'ed with radio_type
	enum radio_type sender;
	int event;
	char mtext[100];
};

int radio_hal_msg_queue_init(enum radio_type radio);
int radio_hal_msg_queue_destroy(enum radio_type radio, int msg_id);
int radio_hal_msg_recv(struct radio_hal_msg_buffer *msg, int msg_id, enum radio_type radio);
int radio_hal_msg_send(struct radio_hal_msg_buffer *msg, int msg_id, enum radio_type radio);

struct radio_context* radio_hal_attach(enum radio_type type);
int radio_hal_dettach(struct radio_context *ctx, enum radio_type type);
#endif
