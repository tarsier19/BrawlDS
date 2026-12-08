#---------------------------------------------------------------------------------
# BrawlDS - Makefile
# Richiede devkitPro con devkitARM, libnds, calico e dswifi.
#---------------------------------------------------------------------------------
ifeq ($(strip $(DEVKITPRO)),)
  ifeq ($(OS),Windows_NT)
    export DEVKITPRO := C:/devkitPro
  else
    export DEVKITPRO := /opt/devkitpro
  endif
endif
export DEVKITARM ?= $(DEVKITPRO)/devkitARM

include $(DEVKITARM)/ds_rules

#---------------------------------------------------------------------------------
# Progetto
#---------------------------------------------------------------------------------
TARGET          := BrawlDS
SOURCES         := source
BUILD           := build
GAME_TITLE      := BrawlDS
GAME_SUBTITLE1  := Platform fighter per Nintendo DS
GAME_SUBTITLE2  := Open source

#---------------------------------------------------------------------------------
# Opzioni di compilazione
#---------------------------------------------------------------------------------
ARCH     := -mthumb -mthumb-interwork
CFLAGS   := -Wall -O2 -march=armv5te -mtune=arm946e-s $(ARCH) \
            -I$(LIBNDS)/include -I$(CALICO)/include -DARM9
LDFLAGS  := -specs=ds_arm9.specs -g $(ARCH) -L$(LIBNDS)/lib -L$(CALICO)/lib
LIBS     := -ldswifi9 -lnds9 -lm
LD       := $(CC)

CFILES   := $(wildcard $(SOURCES)/*.c)
OFILES   := $(patsubst $(SOURCES)/%.c,$(BUILD)/%.o,$(CFILES))
DEPSDIR  := $(BUILD)

.PHONY: all clean

all: $(TARGET).nds

$(TARGET).nds: $(TARGET).elf
$(TARGET).elf: $(OFILES)

$(BUILD)/%.o: $(SOURCES)/%.c | $(BUILD)
	@echo $(notdir $<)
	@$(CC) -MMD -MP -MF $(BUILD)/$*.d $(_EXTRADEFS) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD):
	@mkdir -p $@

clean:
	@echo pulizia...
	@rm -rf $(BUILD) $(TARGET).elf $(TARGET).nds

-include $(wildcard $(BUILD)/*.d)
