# ============================================================================
#  VitaWave - premium music player for PlayStation Vita
#  Build with VitaSDK:  make          -> VitaWave.vpk
#                       make clean
# ============================================================================

TARGET      := VitaWave
TITLE_ID    := VITAWAVE0
APPNAME     := VitaWave
APP_VER     := 01.00

# ---------------------------------------------------------------------------
# Toolchain
# ---------------------------------------------------------------------------
# Host unit tests do not need the cross toolchain.
ifeq ($(filter hosttests help,$(MAKECMDGOALS)),)
  ifeq ($(strip $(VITASDK)),)
    $(error VITASDK is not set. Install VitaSDK and export VITASDK (see README.md))
  endif
endif
export VITASDK

TOOLCHAIN   := $(VITASDK)/bin/arm-vita-eabi
CC          := $(TOOLCHAIN)-gcc
SIZE        := $(TOOLCHAIN)-size
VITA_ELF    := $(VITASDK)/bin/vita-elf-create
VITA_FSELF  := $(VITASDK)/bin/vita-make-fself
VITA_MKSFO  := $(VITASDK)/bin/vita-mksfoex
VITA_PACK   := $(VITASDK)/bin/vita-pack-vpk

# ---------------------------------------------------------------------------
# Sources
# ---------------------------------------------------------------------------
SRC_DIRS    := src src/core src/audio src/net src/library src/ui src/ui/screens src/settings src/input src/platform
SOURCES     := $(foreach d,$(SRC_DIRS),$(wildcard $(d)/*.c))
THIRD       := third_party/cJSON.c

BUILD       := build
OBJS        := $(patsubst %.c,$(BUILD)/%.o,$(SOURCES) $(THIRD))
DEPS        := $(OBJS:.o=.d)
TARGET_ELF  := $(BUILD)/$(TARGET).elf
TARGET_VELF := $(BUILD)/$(TARGET).velf
TARGET_SELF := $(BUILD)/eboot.bin
TARGET_SFO  := $(BUILD)/param.sfo
TARGET_VPK  := $(TARGET).vpk

# ---------------------------------------------------------------------------
# Flags
# ---------------------------------------------------------------------------
INCLUDES := -Isrc -Ithird_party -I$(VITASDK)/arm-vita-eabi/include
CFLAGS   := -std=gnu11 -O2 -g -Wall -Wextra -Wno-unused-parameter \
            -Wno-missing-field-initializers -Wno-sign-compare \
            -ffast-math -fno-math-errno -D_GNU_SOURCE \
            $(INCLUDES)

# Structured curl is linked against mbedTLS by the official VitaSDK packages and
# against OpenSSL in some prebuilt images, so the backend can be overridden:
#   make TLS_LIBS="-lssl -lcrypto"
TLS_LIBS ?= -lmbedtls -lmbedx509 -lmbedcrypto

# Static libraries must come before the Sce*_stub archives.
LIBDIR   := -L$(VITASDK)/arm-vita-eabi/lib
LIBS     := -lmpg123 -lFLAC -lvorbisfile -lvorbis -logg \
            -lcurl $(TLS_LIBS) -lzstd \
            -lvita2d -ljpeg -lpng -lz \
            -lSceAudio_stub -lSceCtrl_stub -lSceTouch_stub -lSceDisplay_stub \
            -lSceGxm_stub -lSceAppMgr_stub -lSceAppUtil_stub \
            -lSceCommonDialog_stub -lSceIme_stub -lScePower_stub -lSceNet_stub \
            -lSceNetCtl_stub -lSceSysmodule_stub -lSceIofilemgr_stub \
            -lSceRtc_stub -lSceKernelThreadMgr_stub -lSceSysmem_stub \
            -lSceProcessmgr_stub -lSceKernelModulemgr_stub -lSceLibKernel_stub \
            -lm -lpthread

LDFLAGS  := -Wl,-q

# ---------------------------------------------------------------------------
# Assets that get packed inside the VPK (app0:/<same path>)
# ---------------------------------------------------------------------------
APP_ASSETS := \
  assets/fonts/Roboto-Regular.ttf \
  assets/fonts/Roboto-Medium.ttf \
  assets/ca/cacert.pem \
  assets/LICENSE-THIRD-PARTY.txt

SYS_ASSETS := \
  assets/pkg/sce_sys/icon0.png \
  assets/pkg/sce_sys/livearea/contents/bg.png \
  assets/pkg/sce_sys/livearea/contents/startup.png \
  assets/pkg/sce_sys/livearea/contents/template.xml

VPK_ARGS := $(foreach f,$(APP_ASSETS),-a $(f)=$(f)) \
            $(foreach f,$(SYS_ASSETS),-a $(f)=$(patsubst assets/pkg/%,%,$(f)))

# ---------------------------------------------------------------------------
# Rules
# ---------------------------------------------------------------------------
.PHONY: all clean cleanall size hosttests assets livearea help

# `help` is the first rule below, so name the real default explicitly.
.DEFAULT_GOAL := all

help:
	@echo "  make            build VitaWave.vpk"
	@echo "  make hosttests  run the host unit tests"
	@echo "  make livearea   regenerate the LiveArea artwork (needs Pillow)"
	@echo "  make size       print ELF section sizes"
	@echo "  make clean      remove build/ and VitaWave.vpk"
	@echo "  make cleanall   also remove host test binaries"

all: $(TARGET_VPK)

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(TARGET_ELF): $(OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(LDFLAGS) $(OBJS) $(LIBDIR) $(LIBS) -o $@

$(TARGET_VELF): $(TARGET_ELF)
	$(VITA_ELF) $< $@

$(TARGET_SELF): $(TARGET_VELF)
	$(VITA_FSELF) -s $< $@

# VERSION must match APP_VER: the installer rejects a bubble whose versions disagree.
$(TARGET_SFO):
	@mkdir -p $(dir $@)
	$(VITA_MKSFO) -s TITLE_ID=$(TITLE_ID) -s APP_VER=$(APP_VER) -s VERSION=$(APP_VER) \
	    -d ATTRIBUTE2=12 "$(APPNAME)" $@

# Regenerate the LiveArea images from assets/artwork. Required after editing artwork:
# a PNG that is not 8-bit indexed makes the Vita fail the install at 99% (0x8010113D).
LIVEAREA_MASTERS := assets/artwork/icon0.png assets/artwork/bg.png assets/artwork/startup.png

livearea: tools/build_livearea.py $(LIVEAREA_MASTERS)
	python3 tools/build_livearea.py

$(TARGET_VPK): $(TARGET_SELF) $(TARGET_SFO) $(APP_ASSETS) $(SYS_ASSETS)
	$(VITA_PACK) -s $(TARGET_SFO) -b $(TARGET_SELF) $(VPK_ARGS) $@
	@echo ""
	@echo "  Checking package against real-hardware install rules"
	@python3 tools/check_vpk.py $@
	@echo "  Built $(TARGET_VPK)  (title id $(TITLE_ID))"
	@echo ""

size: $(TARGET_ELF)
	$(SIZE) $(TARGET_ELF)

clean:
	rm -rf $(BUILD)
	rm -f $(TARGET_VPK)

cleanall: clean
	rm -rf hostbuild

# Native (x86) unit tests for the platform-independent logic modules.
hosttests:
	$(MAKE) -C tests hosttests

-include $(DEPS)
