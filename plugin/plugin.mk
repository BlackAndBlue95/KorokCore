# Builds a KorokCore plugin as an NRO. A plugin's Makefile sets NAME and, if it wants, SOURCES (folders, default source),
# HEAP (bytes of malloc heap, default 0x10000) and DEFINES (more compiler flags), then includes this file. The NRO goes in a mod's romfs as
# korokcore/plugins/$(NAME).nro.

ifeq ($(strip $(DEVKITPRO)),)
$(error set DEVKITPRO to the devkitPro folder)
endif

KC := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))..)
TOOLS := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-
ELF2NRO := $(DEVKITPRO)/tools/bin/elf2nro

SOURCES ?= source
HEAP ?= 0x10000
BUILD := build

ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -fPIC -fvisibility=hidden
FLAGS := -g -O2 -Wall -Werror -ffunction-sections -fdata-sections $(ARCH) -I$(KC)/include $(addprefix -I,$(SOURCES)) \
	-DKC_PLUGIN_NAME='"$(NAME)"' -DKC_PLUGIN_HEAP=$(HEAP) $(DEFINES)
CFLAGS := $(FLAGS) -std=gnu17
CXXFLAGS := $(FLAGS) -std=gnu++23 -fno-rtti -fno-exceptions -fno-asynchronous-unwind-tables -fno-unwind-tables
# data starts on a 16 KB page: hosts with 16 KB pages protect code a page at a time
# -shared goes to the linker alone: given to gcc, it leaves out the C library, which a plugin links
LDFLAGS := $(ARCH) -nostartfiles -Wl,-shared -Wl,-T,$(KC)/misc/link.ld -Wl,--version-script=$(KC)/plugin/plugin.ver \
	-Wl,-z,common-page-size=0x4000 -Wl,-init=__plugin_init -Wl,--gc-sections -Wl,-z,text -Wl,--build-id=sha1 -Wl,--exclude-libs=ALL -Wl,-Map,$(BUILD)/$(NAME).map

SRC := $(foreach d,$(SOURCES),$(wildcard $(d)/*.c $(d)/*.cpp $(d)/*.s)) $(KC)/plugin/crt0.s $(KC)/plugin/runtime.cpp
OBJ := $(addprefix $(BUILD)/,$(addsuffix .o,$(notdir $(SRC))))
vpath % $(SOURCES) $(KC)/plugin

.PHONY: all clean
all: $(NAME).nro

$(NAME).nro: $(BUILD)/$(NAME).elf
	@echo $@
	@$(ELF2NRO) $< $@ > /dev/null

$(BUILD)/$(NAME).elf: $(OBJ)
	@echo $(notdir $@)
	@$(TOOLS)g++ $(LDFLAGS) $(OBJ) -o $@

$(BUILD)/%.c.o: %.c | $(BUILD)
	@echo $(notdir $<)
	@$(TOOLS)gcc -MMD -MP $(CFLAGS) -c $< -o $@

$(BUILD)/%.cpp.o: %.cpp | $(BUILD)
	@echo $(notdir $<)
	@$(TOOLS)g++ -MMD -MP $(CXXFLAGS) -c $< -o $@

$(BUILD)/%.s.o: %.s | $(BUILD)
	@echo $(notdir $<)
	@$(TOOLS)gcc -MMD -MP $(ARCH) -c $< -o $@

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD) $(NAME).nro

-include $(OBJ:.o=.d)
