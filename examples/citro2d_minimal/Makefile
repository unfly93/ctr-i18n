# Minimal citro2d Nintendo 3DS example (SELECT cycles language + smart font probing)
DEVKITPRO ?= /opt/devkitpro
DEVKITARM ?= $(DEVKITPRO)/devkitARM
CTRULIB   ?= $(DEVKITPRO)/libctru
PORTLIBS  ?= $(DEVKITPRO)/portlibs/3ds
3DSXTOOL  ?= $(DEVKITPRO)/tools/bin/3dsxtool

CC        := $(DEVKITARM)/bin/arm-none-eabi-gcc
TARGET    := citro2d_minimal
BUILD_DIR := build

# Include ctr-i18n (all 3 layers enabled: core + 3ds + citro2d)
CTR_I18N_DIR        := ../..
CTR_I18N_ENABLE_3DS := 1
CTR_I18N_ENABLE_C2D := 1
include $(CTR_I18N_DIR)/ctr_i18n.mk

I18N_IDS_H  := $(BUILD_DIR)/app_i18n_ids.h
I18N_DATA_C := $(BUILD_DIR)/app_i18n_data.c

ARCH    := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS  := -std=c11 -Os -Wall -Wextra -Werror $(ARCH) -D__3DS__ \
           -ffunction-sections -fdata-sections \
           $(CTR_I18N_INCLUDES) -I$(BUILD_DIR) -I$(CTRULIB)/include -I$(PORTLIBS)/include
LDFLAGS := -specs=3dsx.specs $(ARCH) -Wl,--gc-sections
LIBS    := -L$(PORTLIBS)/lib -L$(CTRULIB)/lib -lcitro2d -lcitro3d -lctru -lm

LIB_OBJS := $(patsubst %.c,$(BUILD_DIR)/lib_%.o,$(notdir $(CTR_I18N_SRCS)))
OBJS     := $(BUILD_DIR)/main.o $(BUILD_DIR)/app_i18n_data.o $(LIB_OBJS)

vpath %.c $(sort $(dir $(CTR_I18N_SRCS)))

.PHONY: all clean

all: $(BUILD_DIR)/$(TARGET).3dsx

$(eval $(call ctr_i18n_codegen,locales,$(I18N_IDS_H),$(I18N_DATA_C),C2D_STR_,en zh-CN zh-TW ja,g_c2d_i18n_table))

$(BUILD_DIR):
	@mkdir -p $@

$(BUILD_DIR)/main.o: source/main.c $(I18N_IDS_H) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/app_i18n_data.o: $(I18N_DATA_C) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/lib_%.o: %.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/$(TARGET).elf: $(OBJS)
	$(CC) $(LDFLAGS) $(OBJS) $(LIBS) -o $@

$(BUILD_DIR)/$(TARGET).3dsx: $(BUILD_DIR)/$(TARGET).elf
	$(3DSXTOOL) $< $@

clean:
	rm -rf $(BUILD_DIR)
