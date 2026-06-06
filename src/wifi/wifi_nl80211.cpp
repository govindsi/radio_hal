#include <unistd.h>
#include <cstdint>
#include <cstdarg>
#include <cerrno>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <poll.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include "debug.h"
#include "radio_hal.h"
#include "radio_hal_yaml.h"
#include "wifi_hal.h"
#include "wifi_hal_private.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wold-style-cast"

#include <netlink/attr.h>
#include <netlink/genl/ctrl.h>
#include <netlink/genl/genl.h>
#include <netlink/handlers.h>
#include <netlink/msg.h>
#include <netlink/netlink.h>
#include <netlink/socket.h>
#include <linux/if_ether.h>
#include <linux/nl80211.h>

static int wifi_hal_nl_finish_handler(struct nl_msg *msg, void *arg)
{
	int *err = (int *)arg;

	*err = 0;
	return NL_SKIP;
}

static int wifi_hal_nl_ack_handler(struct nl_msg *msg, void *arg)
{
	int *ret = (int *)arg;
	*ret = 0;
	return NL_STOP;
}

void wifi_hal_mac_addr_n2a(char *mac_addr, unsigned char *arg)
{
	int i, l;

	l = 0;
	for (i = 0; i < ETH_ALEN ; i++) {
		if (i == 0) {
			snprintf(mac_addr+l, MAC_ADDRESS_LENGTH, "%02x", arg[i]);
			l += 2;
		} else {
			snprintf(mac_addr+l, MAC_ADDRESS_LENGTH, ":%02x", arg[i]);
			l += 3;
		}
	}
}

int wifi_hal_channel_to_frequency(int chan, enum nl80211_band band)
{
	if (chan <= 0)
		return 0;

	switch (band) {
		case NL80211_BAND_2GHZ:
			if (chan == 14)
				return 2484;
			else if (chan < 14)
				return 2407 + chan * 5;
			break;
		case NL80211_BAND_5GHZ:
			if (chan >= 182 && chan <= 196)
				return 4000 + chan * 5;
			else
				return 5000 + chan * 5;
			break;
		case NL80211_BAND_60GHZ:
			if (chan < 5)
				return 56160 + chan * 2160;
			break;
		default:
			;
	}

	return 0;
}

__attribute__((unused)) int wifi_hal_frequency_to_channel(int freq)
{
	if (freq == 2484)
		return 14;
	else if (freq < 2484)
		return (freq - 2407) / 5;
	else if (freq >= 4910 && freq <= 4980)
		return (freq - 4000) / 5;
	else if (freq <= 45000)
		return (freq - 5000) / 5;
	else if (freq >= 58320 && freq <= 64800)
		return (freq - 56160) / 2160;
	else
		return 0;
}

void wifi_hal_read_iface_mac(struct wifi_softc *sc, char *mac_addr, int index)
{
	struct ifreq if_req = {{0}};
	int fd = socket(AF_INET, SOCK_DGRAM, 0);
	unsigned char *mac;

	if_req.ifr_addr.sa_family = AF_INET;
	strncpy(if_req.ifr_name, sc->nl_ctx.ifname[index], RADIO_IFNAME_SIZE-1);
	ioctl(fd, SIOCGIFHWADDR, &if_req);
	close(fd);
	mac = (unsigned char*)if_req.ifr_hwaddr.sa_data;
	wifi_hal_mac_addr_n2a(sc->mac_addr[index], mac);
	wifi_hal_mac_addr_n2a(mac_addr, mac);
}

static int wifi_hal_ifname_resp_hdlr(struct nl_msg *msg, void *arg) {
	struct wifi_softc *sc = (struct wifi_softc *) arg;
	struct netlink_ctx *nl_ctx = &sc->nl_ctx;
	struct genlmsghdr *hdr = (struct genlmsghdr *) nlmsg_data(nlmsg_hdr(msg));
	struct nlattr *tb_msg[NL80211_ATTR_MAX + 1];

	nla_parse(tb_msg,
			  NL80211_ATTR_MAX,
			  genlmsg_attrdata(hdr, 0),
			  genlmsg_attrlen(hdr, 0),
			  nullptr);

	for (int i = 0; i < WIFI_RADIO_MAX; i++) {

		for (int x=0; x < WIFI_RADIO_MAX; x++){

			if (strncmp(nl_ctx->ifname[x], nla_get_string(tb_msg[NL80211_ATTR_IFNAME]), \
					strlen(nla_get_string(tb_msg[NL80211_ATTR_IFNAME]))) == 0) {
				goto skip;
			}
		}

		if (nl_ctx->ifname[i][0] == '\0' && tb_msg[NL80211_ATTR_IFNAME]) {
			snprintf(nl_ctx->ifname[i], RADIO_IFNAME_SIZE, "%s", nla_get_string(tb_msg[NL80211_ATTR_IFNAME]));
			nl_ctx->ifindex[i] = (int) nla_get_u32(tb_msg[NL80211_ATTR_IFINDEX]);
		}

		if (nl_ctx->phyname[i][0] == '\0' && tb_msg[NL80211_ATTR_WIPHY]) {
			snprintf(nl_ctx->phyname[i], RADIO_PHYNAME_SIZE, "%d", nla_get_u32(tb_msg[NL80211_ATTR_WIPHY]));
			sc->radio_amount += 1;
		}
skip:
		asm("NOP");
	}

	return NL_SKIP;
}

static int wifi_hal_connection_info_hdlr(struct nl_msg *msg, void *arg)
{
	struct wifi_softc *sc = (struct wifi_softc *)arg;
	struct netlink_ctx *nl_ctx = &sc->nl_ctx;
	struct nlattr *tb_msg[NL80211_ATTR_MAX + 1];
	struct genlmsghdr *hdr = (struct genlmsghdr *)nlmsg_data(nlmsg_hdr(msg));
	struct nlattr *sinfo[NL80211_STA_INFO_MAX + 1];
	struct nlattr *rinfo[NL80211_RATE_INFO_MAX + 1];
	static struct nla_policy sta_info[NL80211_STA_INFO_MAX + 1] = {{0}};
	static struct nla_policy rate_info[NL80211_RATE_INFO_MAX + 1] = {{0}};

	sta_info[NL80211_STA_INFO_INACTIVE_TIME].type = NLA_U32;
	sta_info[NL80211_STA_INFO_RX_BYTES].type = NLA_U32;
	sta_info[NL80211_STA_INFO_TX_BYTES].type = NLA_U32;
	sta_info[NL80211_STA_INFO_RX_PACKETS].type = NLA_U32;
	sta_info[NL80211_STA_INFO_TX_PACKETS].type = NLA_U32;
	sta_info[NL80211_STA_INFO_SIGNAL].type = NLA_U8;
	sta_info[NL80211_STA_INFO_TX_BITRATE].type = NLA_NESTED;
	sta_info[NL80211_STA_INFO_RX_BITRATE].type = NLA_NESTED;
	sta_info[NL80211_STA_INFO_LLID].type = NLA_U16;
	sta_info[NL80211_STA_INFO_PLID].type = NLA_U16;
	sta_info[NL80211_STA_INFO_PLINK_STATE].type = NLA_U8;
	rate_info[NL80211_RATE_INFO_BITRATE].type = NLA_U16;
	rate_info[NL80211_RATE_INFO_MCS].type = NLA_U8;
	rate_info[NL80211_RATE_INFO_40_MHZ_WIDTH].type = NLA_FLAG;
	rate_info[NL80211_RATE_INFO_SHORT_GI].type = NLA_FLAG;

	nla_parse(tb_msg,
			NL80211_ATTR_MAX,
			genlmsg_attrdata(hdr, 0),
			genlmsg_attrlen(hdr, 0),
			nullptr);

	if (!tb_msg[NL80211_ATTR_STA_INFO]) {
		hal_err(HAL_DBG_WIFI, "failed to parse sta info\n");
		return NL_SKIP;
	}

	if (nla_parse_nested(sinfo, NL80211_STA_INFO_MAX,
				tb_msg[NL80211_ATTR_STA_INFO], sta_info)) {
		hal_err(HAL_DBG_WIFI, "failed to parse nested sta info\n");
		return NL_SKIP;
	}

	if (sinfo[NL80211_STA_INFO_SIGNAL]) {
		for (int i=0; i < sc->radio_amount; i++) {
			if (nl_ctx->ifindex[i] == (int)nla_get_u32(tb_msg[NL80211_ATTR_IFINDEX])) {
				sc->signal[i] = (unsigned char) nla_get_u8(sinfo[NL80211_STA_INFO_SIGNAL]);
			}
		}
	}

	if (sinfo[NL80211_STA_INFO_TX_BITRATE])
	{
		if (nla_parse_nested(rinfo, NL80211_RATE_INFO_MAX, sinfo[NL80211_STA_INFO_TX_BITRATE], rate_info)) {
			hal_err(HAL_DBG_WIFI, "failed to parse nested rate attributes!\n");
		}
		else {
			for (int i=0; i < sc->radio_amount; i++) {
				if ((nl_ctx->ifindex[i] == (int)nla_get_u32(tb_msg[NL80211_ATTR_IFINDEX])) &&
						rinfo[NL80211_RATE_INFO_BITRATE]) {
					sc->txrate[i] = nla_get_u16(rinfo[NL80211_RATE_INFO_BITRATE])/10;
				}
			}
		}
	}

	if (sinfo[NL80211_STA_INFO_RX_BITRATE])
	{
		if (nla_parse_nested(rinfo, NL80211_RATE_INFO_MAX,
					sinfo[NL80211_STA_INFO_RX_BITRATE], rate_info))
		{
			hal_err(HAL_DBG_WIFI, "failed to parse nested rate attributes!\n");
		}
		else {

			for (int i=0; i < sc->radio_amount; i++) {
				if ((nl_ctx->ifindex[i] == (int)nla_get_u32(tb_msg[NL80211_ATTR_IFINDEX])) &&
					rinfo[NL80211_RATE_INFO_BITRATE]) {
					sc->rxrate[i] = nla_get_u16(rinfo[NL80211_RATE_INFO_BITRATE])/10;
				}
			}
		}
	}

	return NL_SKIP;
}

int wifi_hal_register_nl_cb(struct wifi_softc *sc)
{
	struct netlink_ctx *nl_ctx = &sc->nl_ctx;

	nl_ctx->if_cb = nl_cb_alloc(DEBUG?NL_CB_DEBUG:NL_CB_DEFAULT);
	if (!nl_ctx->if_cb)
	{
		hal_err(HAL_DBG_WIFI, "failed to allocate if NL callback.\n");
		goto error;
	}

	nl_ctx->link_info_cb = nl_cb_alloc(DEBUG?NL_CB_DEBUG:NL_CB_DEFAULT);
	if (!nl_ctx->link_info_cb)
	{
		hal_err(HAL_DBG_WIFI, "failed to allocate link info NL callback.\n");
		goto error;
	}

	nl_ctx->set_cb = nl_cb_alloc(DEBUG?NL_CB_DEBUG:NL_CB_DEFAULT);
	if (!nl_ctx->set_cb)
	{
		hal_err(HAL_DBG_WIFI, "failed to allocate set param NL callback.\n");
		goto error;
	}

	nl_cb_set(nl_ctx->if_cb, NL_CB_VALID , NL_CB_CUSTOM, wifi_hal_ifname_resp_hdlr, sc);
	nl_cb_set(nl_ctx->if_cb, NL_CB_FINISH, NL_CB_CUSTOM, wifi_hal_nl_finish_handler, &(nl_ctx->if_cb_err));
	nl_cb_set(nl_ctx->link_info_cb, NL_CB_VALID , NL_CB_CUSTOM, wifi_hal_connection_info_hdlr, sc);
	nl_cb_set(nl_ctx->link_info_cb, NL_CB_FINISH, NL_CB_CUSTOM, wifi_hal_nl_finish_handler, &(nl_ctx->linkinfo_cb_err));
	nl_cb_set(nl_ctx->set_cb, NL_CB_ACK, NL_CB_CUSTOM, wifi_hal_nl_ack_handler, &(nl_ctx->set_cb_err));
	nl_cb_set(nl_ctx->set_cb, NL_CB_FINISH, NL_CB_CUSTOM, wifi_hal_nl_finish_handler, &(nl_ctx->set_cb_err));

	return 0;

error:
	nl_cb_put(nl_ctx->set_cb );
	nl_cb_put(nl_ctx->if_cb );
	nl_cb_put(nl_ctx->link_info_cb);
	return -ENOMEM;
}

__attribute__((unused)) static int wifi_hal_switch_channel(struct netlink_ctx *nl_ctx, char *channel,
		unsigned int count)
{
	static const struct {
		const char *name;
		unsigned int val;
	} htmap[] = {
		{ .name = "HT20", .val = NL80211_CHAN_HT20, },
		{ .name = "HT40+", .val = NL80211_CHAN_HT40PLUS, },
		{ .name = "HT40-", .val = NL80211_CHAN_HT40MINUS, },
	};
	unsigned int htval = NL80211_CHAN_NO_HT;
	enum nl80211_band band;
	long unsigned int i;
	char *end;
	int err = 0;
	struct nl_msg* ch_sw_msg = nlmsg_alloc();
	int chan;

	if (!ch_sw_msg) {
		hal_err(HAL_DBG_WIFI, "failed to allocate ch switch NL message.\n");
		return -ENOMEM;
	}

	genlmsg_put(ch_sw_msg,
			NL_AUTO_PORT,
			NL_AUTO_SEQ,
			nl_ctx->nl80211_id,
			0,
			NLM_F_DUMP,
			NL80211_CMD_GET_STATION,
			0);

	chan = (int)strtoul(channel, &end, 10);
	band = chan <= 14 ? NL80211_BAND_2GHZ : NL80211_BAND_5GHZ;
	chan = wifi_hal_channel_to_frequency(chan, band);

	NLA_PUT_U32(ch_sw_msg, NL80211_ATTR_WIPHY_FREQ, chan);
	NLA_PUT_U32(ch_sw_msg, NL80211_ATTR_CH_SWITCH_COUNT, count);

	for (i = 0; i < sizeof(htmap)/sizeof(htmap[0]); i++) {
		if (strcasecmp(htmap[i].name, channel) == 0) {
			htval = htmap[i].val;
			break;
		}
	}

	NLA_PUT_U32(ch_sw_msg, NL80211_ATTR_WIPHY_CHANNEL_TYPE, htval);

	nl_ctx->csa_cb_err = 1;
	err = nl_send_auto((nl_sock *)(nl_ctx->sock), ch_sw_msg);
	while (nl_ctx->csa_cb_err > 0)
	{
		nl_recvmsgs((nl_sock *)nl_ctx->sock, nl_ctx->gen_nl_cb);
	}
	nlmsg_free(ch_sw_msg);

	return 0;

nla_put_failure:
	nlmsg_free(ch_sw_msg);
	return err;
}

int wifi_hal_nl80211_attach(struct wifi_softc *sc)
{
	struct netlink_ctx *nl_ctx = &sc->nl_ctx;
	struct nl_sock *sock;
	int err;

	nl_ctx->sock = nl_socket_alloc();
	if (!nl_ctx->sock) {
		hal_err(HAL_DBG_WIFI, "failed to alloc netlink socket\n");
		return -ENOMEM;
	}
	sock = nl_ctx->sock;
	err = genl_connect(sock);
	if (err) {
		hal_err(HAL_DBG_WIFI, "failed to connect to genl\n");
		goto out;
	}

	nl_ctx->nl80211_id = -1;
	nl_ctx->nl80211_id = genl_ctrl_resolve(sock, "nl80211");
	if (nl_ctx->nl80211_id < 0) {
		hal_err(HAL_DBG_WIFI, "nl80211 ctrl resolve failed\n");
		err = -EINVAL;
		goto out;
	}

	return 0;

out:
	nl_socket_free(sock);
	return err;
}

void wifi_hal_nl80211_dettach(struct wifi_softc *sc)
{
	struct netlink_ctx *nl_ctx = &sc->nl_ctx;
	nl_socket_free(nl_ctx->sock);
	nl_cb_put(nl_ctx->if_cb );
	nl_cb_put(nl_ctx->link_info_cb);
}

__attribute__((unused)) int wifi_hal_nl80211_tx_frame(struct netlink_ctx *nl_ctx, void *action_frame, size_t len, int index)
{
	char cmd = NL80211_CMD_FRAME;
	struct nl_msg *nl_msg = nullptr;
	struct nl_cb *s_cb;
	int err = -1;

	s_cb = nl_cb_alloc(NL_CB_DEBUG);
	if (!s_cb) {
		hal_err(HAL_DBG_WIFI, "failed to allocate nl callback\n");
		err = -ENOMEM;
		goto nla_put_failure;
	}
	nl_socket_set_cb(nl_ctx->sock, s_cb);

	nl_msg = nlmsg_alloc();
	if (!nl_msg) {
		hal_err(HAL_DBG_WIFI, "failed to allocate netlink message\n");
		err = -ENOMEM;
		goto nla_put_failure;
	}

	genlmsg_put(nl_msg, 0, 0, nl_ctx->nl80211_id, 0, 0, cmd, 0);
	NLA_PUT_U32(nl_msg, NL80211_ATTR_IFINDEX, nl_ctx->ifindex[index]);
	NLA_PUT(nl_msg, NL80211_ATTR_FRAME, len, action_frame);
	NLA_PUT_FLAG(nl_msg, NL80211_ATTR_DONT_WAIT_FOR_ACK);
	/* To Do: populate NL80211_ATTR_WIPHY_FREQ from mesh link*/
	err = nl_send_auto_complete(nl_ctx->sock, nl_msg);
	if (err < 0)
		goto nla_put_failure;

	nl_wait_for_ack(nl_ctx->sock);
	nlmsg_free(nl_msg);
	return 0;

nla_put_failure:
	nl_cb_put(s_cb);
	nlmsg_free(nl_msg);
	return err;
}

int wifi_hal_get_interface(struct netlink_ctx *nl_ctx)
{
	struct nl_msg* if_get_msg = nlmsg_alloc();
	int err = 0;
	if (!if_get_msg) {
		hal_err(HAL_DBG_WIFI, "failed to allocate if get NL  message.\n");
		return -ENOMEM;
	}
	genlmsg_put(if_get_msg,
			NL_AUTO_PORT,
			NL_AUTO_SEQ,
			nl_ctx->nl80211_id,
			0,
			NLM_F_DUMP,
			NL80211_CMD_GET_INTERFACE,
			0);
	nl_ctx->if_cb_err = 1;
	err = nl_send_auto(nl_ctx->sock, if_get_msg);
	if (err<0) {
		hal_err(HAL_DBG_WIFI, "nl_send_auto failed");
		return -1;
	}

	while (nl_ctx->if_cb_err > 0)
	{
		nl_recvmsgs(nl_ctx->sock, nl_ctx->if_cb);
	}
	nlmsg_free(if_get_msg);

	if (!nl_ctx->ifindex[WIFI_RADIO_0])
		return -EINVAL;

	return 0;
}

int wifi_hal_get_stainfo(struct netlink_ctx *nl_ctx, int index)
{
	struct nl_msg* sta_info_msg = nlmsg_alloc();
	int err = 0;

	if (!sta_info_msg) {
		hal_err(HAL_DBG_WIFI, "failed to allocate sta info  NL  message.\n");
		return -ENOMEM;
	}
	genlmsg_put(sta_info_msg,
			NL_AUTO_PORT,
			NL_AUTO_SEQ,
			nl_ctx->nl80211_id,
			0,
			NLM_F_DUMP,
			NL80211_CMD_GET_STATION,
			0);

	nl_ctx->linkinfo_cb_err = 1;
	nla_put_u32(sta_info_msg, NL80211_ATTR_IFINDEX, nl_ctx->ifindex[index]);
	err = nl_send_auto(nl_ctx->sock, sta_info_msg);
	if (err<0) {
		hal_err(HAL_DBG_WIFI, "nl_send_auto failed");
		return -1;
	}

	while (nl_ctx->linkinfo_cb_err > 0)
	{
		nl_recvmsgs(nl_ctx->sock, nl_ctx->link_info_cb);
	}
	nlmsg_free(sta_info_msg);

	return 0;
}

int wifi_hal_set_distance(struct netlink_ctx *nl_ctx, int index, struct wifi_config *config)
{
	struct nl_msg* msg = nlmsg_alloc();
	int ret = 0;
	unsigned int coverage;
	char *err;
	long value;

	if (!msg) {
		hal_err(HAL_DBG_WIFI, "failed to allocate NL80211 message.\n");
		return -ENOMEM;
	}

	/* Create the message, so it will send a command to the nl80211 interface. */
	genlmsg_put(msg, 0, 0,	nl_ctx->nl80211_id, 0, 0, NL80211_CMD_SET_WIPHY, 0);
	nl_ctx->set_cb_err = 1;

	/* Add specific attributes to change the distance of the device. */
	errno = 0;
	value = strtol(nl_ctx->phyname[index], &err, 10);

	if (errno != 0) {
		hal_err(HAL_DBG_WIFI, "phyname error");
		return -1;
	}

	if (err == nl_ctx->phyname[index]) {
		hal_err(HAL_DBG_WIFI, "No phyname digits were found\n");
		return -1;
	}

	NLA_PUT_U32(msg, NL80211_ATTR_WIPHY, (int)value);
	/*
	* Divide double the distance by the speed of light
	* in m/usec (300) to get round-trip time in microseconds
	* and then divide the result by three to get coverage class
	* as specified in IEEE 802.11-2007 table 7-27.
	* Values are rounded upwards.
	*/
	coverage = (config->distance + 449) / 450;
	if (coverage > 255)
		goto invalid_distance;

	NLA_PUT_U32(msg, NL80211_ATTR_WIPHY_COVERAGE_CLASS, coverage);

	/* Finally send it and receive the amount of bytes sent. */
	ret = nl_send_auto(nl_ctx->sock, msg);

	if (ret<0)
		goto nla_put_failure;

	while (nl_ctx->set_cb_err > 0)
	{
		nl_recvmsgs(nl_ctx->sock, nl_ctx->set_cb);
	}

	nlmsg_free(msg);
	return EXIT_SUCCESS;

invalid_distance:
nla_put_failure:
	nlmsg_free(msg);
	return -EXIT_FAILURE;
}

int wifi_hal_set_txpower(struct netlink_ctx *nl_ctx, int index, struct wifi_config *config)
{
	struct nl_msg* msg = nlmsg_alloc();
	int ret = 0;

	if (!msg) {
		hal_err(HAL_DBG_WIFI, "failed to allocate NL80211 message.\n");
		return -ENOMEM;
	}

    /* Create the message, so it will send a command to the nl80211 interface. */
	genlmsg_put(msg, 0, 0,	nl_ctx->nl80211_id, 0, 0, NL80211_CMD_SET_WIPHY, 0);

	nl_ctx->set_cb_err = 1;
	/* Add specific attributes to change the txpower of the device. */
	NLA_PUT_U32(msg, NL80211_ATTR_IFINDEX, if_nametoindex(nl_ctx->ifname[index]));
	NLA_PUT_U32(msg, NL80211_ATTR_WIPHY_TX_POWER_SETTING, NL80211_TX_POWER_LIMITED);
	NLA_PUT_U32(msg, NL80211_ATTR_WIPHY_TX_POWER_LEVEL, config->tx_power * 100); // dbm to mdBm

	/* Finally send it and receive the amount of bytes sent. */
	ret = nl_send_auto(nl_ctx->sock, msg);
	if (ret<0)
		goto nla_put_failure;

	while (nl_ctx->set_cb_err > 0)
	{
		nl_recvmsgs(nl_ctx->sock, nl_ctx->set_cb);
	}

	nlmsg_free(msg);
	return EXIT_SUCCESS;

nla_put_failure:
	nlmsg_free(msg);
	return -EXIT_FAILURE;
}

int wifi_hal_set_country(struct netlink_ctx *nl_ctx, int index, struct wifi_config *config)
{
	struct nl_msg* msg = nlmsg_alloc();
	int ret = 0;

	if (!msg) {
		hal_err(HAL_DBG_WIFI, "failed to allocate NL80211 message.\n");
		return -ENOMEM;
	}

	/* Create the message, so it will send a command to the nl80211 interface. */
	genlmsg_put(msg, 0, 0,	nl_ctx->nl80211_id, 0, 0, NL80211_CMD_REQ_SET_REG, 0);

	nl_ctx->set_cb_err = 1;
	/* Add specific attributes to change the country of the device. */
	NLA_PUT_STRING(msg, NL80211_ATTR_REG_ALPHA2, config->country);

	/* Finally send it and receive the amount of bytes sent. */
	ret = nl_send_auto(nl_ctx->sock, msg);
	if (ret<0)
		goto nla_put_failure;

	while (nl_ctx->set_cb_err > 0)
	{
		nl_recvmsgs(nl_ctx->sock, nl_ctx->set_cb);
	}

	nlmsg_free(msg);
	return EXIT_SUCCESS;

nla_put_failure:
	nlmsg_free(msg);
	return -EXIT_FAILURE;
}


int wifi_hal_set_mesh_fwding(struct netlink_ctx *nl_ctx, int index, struct wifi_config *config)
{
	struct nl_msg* msg = nlmsg_alloc();
	int ret = 0;
	struct nlattr *container;
	uint8_t value = (uint8_t) 0;

	if (!msg) {
		hal_err(HAL_DBG_WIFI, "failed to allocate NL80211 message.\n");
		goto nla_put_failure;
	}

	genlmsg_put(msg, 0, 0,	nl_ctx->nl80211_id, 0, 0, NL80211_CMD_SET_MESH_PARAMS, 0);
	NLA_PUT_U32(msg, NL80211_ATTR_IFINDEX, if_nametoindex(nl_ctx->ifname[index]));

	/* Create the message, so it will send a command to the nl80211 interface. */
	container = nla_nest_start(msg, NL80211_ATTR_MESH_CONFIG);
	if (!container)
		goto nla_put_failure;
	/* Add specific attributes to change the mesh fwding of the device. */
	value = config->mesh_fwding;
	nla_put(msg, NL80211_MESHCONF_FORWARDING, sizeof(uint8_t), &value);
	nla_nest_end(msg, container);

	/* Finally send it and receive the amount of bytes sent. */
	ret = nl_send_auto_complete(nl_ctx->sock, msg);
	if (ret<0)
		goto nla_put_failure;

	nl_ctx->set_cb_err = 1;
	while (nl_ctx->set_cb_err > 0)
	{
		nl_recvmsgs(nl_ctx->sock, nl_ctx->set_cb);
	}

	nlmsg_free(msg);
	return EXIT_SUCCESS;

nla_put_failure:
	nlmsg_free(msg);
	return -EXIT_FAILURE;
}

#pragma GCC diagnostic pop
