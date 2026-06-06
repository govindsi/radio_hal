ifeq ($(RADIO_HAL_UNIT_TEST),1)
ALL=radio_hal_daemon
else
ALL=radio_manager
endif

UNIT_TEST_BIN=radio_hal_unit_tests

all: ${ALL}

LDFLAGS += -rdynamic
INC_DIR = inc
SRC_DIR = src
CMN_SRC_DIR = common
WIFI_HAL_DIR = wifi
WPA_CTL_DIR = wpa_socket
MODEM_HAL_DIR = modem
AT_CTL_DIR = at

ifndef CXX
CXX=g++
endif

ifndef CC
CC=gcc
endif

ifndef CXXSTD
CXXSTD=gnu++14
endif

ifndef CSTD
CSTD=gnu11
endif

SYSROOT_DIR := $(if $(DEPS_ROOT),$(DEPS_ROOT),$(TARGET_DIR))
ifneq ($(SYSROOT_DIR),)
SYSROOT_LIB = -L$(SYSROOT_DIR)/usr/lib/$(shell $(CC) -dumpmachine)
SYSROOT_INC = -I$(SYSROOT_DIR)/usr/include -I$(SYSROOT_DIR)/usr/include/libnl3/
PKG_CONFIG_PATH := $(SYSROOT_DIR)/usr/lib/pkgconfig:$(SYSROOT_DIR)/usr/lib/$(shell $(CC) -dumpmachine)/pkgconfig:$(PKG_CONFIG_PATH)
export PKG_CONFIG_PATH
else
SYSROOT_INC = -I/usr/include/libnl3/
endif

ifndef CFLAGS
ifeq ($(RADIO_HAL_UNIT_TEST),1)
CXXFLAGS = -DRADIO_HAL_UNIT_TEST
endif
COMMON_INC = -I$(INC_DIR)/ \
				-I$(SRC_DIR)/$(WIFI_HAL_DIR)/ \
				-I$(SRC_DIR)/$(MODEM_HAL_DIR)/ \
				-I$(SRC_DIR)/$(MODEM_HAL_DIR)/$(AT_CTL_DIR)/ \
				-I$(SRC_DIR)/$(WIFI_HAL_DIR)/$(WPA_CTL_DIR)/ \
				$(SYSROOT_INC)
CFLAGS = -MMD -O2 -Wall -Werror -g -fPIC $(COMMON_INC) -std=${CSTD}
CXXFLAGS += -MMD -O2 -Wall -Werror -g -fPIC $(COMMON_INC) -std=${CXXSTD}
endif

LDFLAGS_LIBS=$(shell pkg-config --libs libnl-3.0 libnl-genl-3.0 yaml-0.1 2>/dev/null)
ifeq ($(LDFLAGS_LIBS),)
LDFLAGS_LIBS=-lnl-3 -lnl-genl-3 -lyaml
endif
LDFLAGS=$(SYSROOT_LIB) $(LDFLAGS_LIBS)

PLATFORM ?= linux
PLATFORM_DIR = platform

ifeq ($(PLATFORM),stub)
CXXFLAGS += -DRADIO_HAL_PLATFORM_STUB
PLATFORM_SRC = $(SRC_DIR)/$(PLATFORM_DIR)/stub/platform_stub.cpp
else
PLATFORM_SRC = $(SRC_DIR)/$(PLATFORM_DIR)/linux/shell_linux.cpp \
		$(SRC_DIR)/$(PLATFORM_DIR)/linux/debugfs_linux.cpp \
		$(SRC_DIR)/$(PLATFORM_DIR)/linux/modem_backend_linux.cpp
endif
PLATFORM_SRC += $(SRC_DIR)/$(PLATFORM_DIR)/platform_factory.cpp
PLATFORM_OBJ = $(PLATFORM_SRC:.cpp=.o)

ifeq ($(RADIO_HAL_UNIT_TEST),1)
OBJ=$(SRC_DIR)/$(CMN_SRC_DIR)/radio_hal_main.o
else
OBJ=$(SRC_DIR)/$(CMN_SRC_DIR)/radio_mgmr.o
endif
OBJ+=$(SRC_DIR)/$(CMN_SRC_DIR)/radio_hal_yaml.o \
				$(SRC_DIR)/$(CMN_SRC_DIR)/radio_hal_common.o \
				$(SRC_DIR)/$(CMN_SRC_DIR)/radio_hal_factory.o \
				$(SRC_DIR)/$(CMN_SRC_DIR)/radio_context.o \
				$(SRC_DIR)/$(CMN_SRC_DIR)/radio_hal_msg.o \
				$(SRC_DIR)/$(CMN_SRC_DIR)/radio_ipc.o \
				$(SRC_DIR)/$(WIFI_HAL_DIR)/$(WPA_CTL_DIR)/os_unix.o \
				$(SRC_DIR)/$(WIFI_HAL_DIR)/$(WPA_CTL_DIR)/wpa_ctrl.o \
				$(SRC_DIR)/$(WIFI_HAL_DIR)/wifi_stats.o \
				$(SRC_DIR)/$(WIFI_HAL_DIR)/wifi_nl80211.o \
				$(SRC_DIR)/$(WIFI_HAL_DIR)/wifi_wpa.o \
				$(SRC_DIR)/$(WIFI_HAL_DIR)/wifi_events.o \
				$(SRC_DIR)/$(WIFI_HAL_DIR)/wifi_hal_main.o \
				$(SRC_DIR)/$(MODEM_HAL_DIR)/modem_device.o \
				$(SRC_DIR)/$(MODEM_HAL_DIR)/modem_connect.o \
				$(SRC_DIR)/$(MODEM_HAL_DIR)/modem_events.o \
				$(SRC_DIR)/$(MODEM_HAL_DIR)/modem_hal_main.o \
				$(SRC_DIR)/$(MODEM_HAL_DIR)/$(AT_CTL_DIR)/at_tok.o \
				$(SRC_DIR)/$(MODEM_HAL_DIR)/$(AT_CTL_DIR)/atchannel.o \
				$(SRC_DIR)/$(MODEM_HAL_DIR)/$(AT_CTL_DIR)/misc.o \
				$(SRC_DIR)/stub/stub_hal_main.o \
				$(PLATFORM_OBJ) \

%.o: %.cpp
	$(CXX) -c -fPIC  $(CXXFLAGS) ${COPTS} $< -o $@
	@echo " CXX " $<

%.o: %.c
	$(CC) -c -fPIC  $(CFLAGS) ${COPTS} $< -o $@ -pthread
	@echo " CC " $<

libradio_hal.so: $(OBJ)
	$(CXX) $(LDFLAGS) -o $@ $(CFLAGS) -shared -fPIC $^

${ALL}: libradio_hal.so
	$(CXX) -o $@ $(CXXFLAGS) $(CXXFLAGS) -Wall $^ -L. -lradio_hal $(LDFLAGS)

$(UNIT_TEST_BIN): test/test_unit.o libradio_hal.so
	$(CXX) -o $@ $(CXXFLAGS) $^ -L. -lradio_hal $(LDFLAGS) -pthread

test: $(UNIT_TEST_BIN)
	LD_LIBRARY_PATH=.:$$LD_LIBRARY_PATH ./$(UNIT_TEST_BIN)

check: all test

install:
	cp -a -f ${ALL} $(INSTALL_ROOT)/usr/bin/
	cp -a -f libradio_hal.so $(INSTALL_ROOT)/usr/lib/

clean:
	rm -frv *.so $(OBJ) $(OBJ:.o=.d) $(PLATFORM_OBJ:.o=.d) test/test_unit.o test/test_unit.d \
		${ALL} ${UNIT_TEST_BIN} radio_hal_daemon radio_manager

rebuild:
	$(MAKE) clean
	$(MAKE) all
