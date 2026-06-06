#ifndef IRADIO_HAL_HPP
#define IRADIO_HAL_HPP

enum radio_type;

struct radio_context;

class IRadioHal {
public:
	virtual ~IRadioHal() = default;

	virtual int open(radio_context *ctx, radio_type type) = 0;
	virtual int close(radio_context *ctx, radio_type type) = 0;
	virtual void eventLoop(radio_context *ctx) = 0;
	virtual int getHalVersion(char *version) = 0;
};

class IWifiHal : public IRadioHal {
public:
	virtual int getNoOfRadio(radio_context *ctx, unsigned long *no, radio_type type) = 0;
	virtual int getIfaceName(radio_context *ctx, char *name, int radio_index) = 0;
	virtual int getMacAddress(radio_context *ctx, char *mac_addr, int radio_index) = 0;
	virtual int getRssi(radio_context *ctx, int radio_index) = 0;
	virtual int getTxRate(radio_context *ctx, int radio_index) = 0;
	virtual int getRxRate(radio_context *ctx, int radio_index) = 0;
	virtual int getScanResults(radio_context *ctx, char *results, int index) = 0;
	virtual int connectAp(radio_context *ctx, int index) = 0;
	virtual int createAp(radio_context *ctx, int index) = 0;
	virtual int joinMesh(radio_context *ctx, int index) = 0;
	virtual int getFwStats(radio_context *ctx, char *buf, int buf_size, int radio_index) = 0;
	virtual int captureSpectralData(radio_context *ctx, int radio_index) = 0;
};

class IModemHal : public IRadioHal {
public:
	virtual int connect(radio_context *ctx) = 0;
	virtual int getRssi(radio_context *ctx, int radio_index) = 0;
};

#endif
