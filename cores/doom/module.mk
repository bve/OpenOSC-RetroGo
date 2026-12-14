DOOM_DIR := $(BUILD)/doom
DOOM_ENGINE := $(DOOM_DIR)/engine
DOOM_PORT := $(DOOM_DIR)/port
DOOM_WAD := $(BUILD)/dist/DOOM1.WAD

# Discover the engine sources in a fresh make invocation after generation.
.PHONY: doom doom-check
doom: $(BUILD)/dist/doom.rgc

doom-check: doom
	+$(MAKE) DOOM_PREPARED=1 doom-test

ifndef DOOM_PREPARED
.PHONY: doom-prepare
$(BUILD)/dist/doom.rgc: doom-prepare
	+$(MAKE) DOOM_PREPARED=1 $@

doom-prepare:
	@command -v "$(CC_ARM)" >/dev/null || { \
	    echo "Install the OpenOSC ARM toolchain or set ARM_PREFIX. See cores/doom/README.md."; exit 1; }
	$(PYTHON) cores/doom/prepare.py "$(DOOM_DIR)" "$(IWAD)" "$(DMC_DIR)"
else
doom_sources := $(wildcard cores/doom/*.c) \
    $(filter-out $(addprefix $(DOOM_ENGINE)/,am_map.c m_misc.c w_wad.c w_file.c z_zone.c),\
                 $(wildcard $(DOOM_ENGINE)/*.c)) \
    $(wildcard $(DOOM_PORT)/render/*.c $(DOOM_PORT)/obj/*.c) \
    $(addprefix $(DOOM_PORT)/data/,crc32.c fetch.c rec.c) \
    $(addprefix $(DOOM_PORT)/game/,fe_glue.c g_save.c l_menu.c l_wi.c l_finale.c) \
    $(DOOM_PORT)/math/trig.c $(addprefix $(DOOM_DIR)/gen/,info.c trig_tables.c view.c)
doom_flags := -Os -std=gnu11 -fwrapv -fsigned-char -DRG_WAD -DPLAT_HOST -DR_FRAME_HOST=16384 \
    -Icores/doom $(addprefix -I$(DOOM_DIR)/,engine platform gen) \
    $(addprefix -I$(DOOM_PORT)/,data render obj math game ovl)

# The linker discards .ARM.exidx. Resolve its newlib setjmp personality
# reference without pulling unwinding and process termination into the core.
$(BUILD)/modules/doom/%.o: private MODULE_FLAGS += -flto
$(BUILD)/modules/doom/module.elf: private LINK += -Os -flto -Wl,--defsym=__aeabi_unwind_cpp_pr0=0 \
    -Wl,-u,rg_open,-u,rg_run,-u,rg_save,-u,rg_load

$(DOOM_DIR)/smoke: cores/doom/tests/smoke.c $(doom_sources) cores/doom/module.mk include/retrogo/core.h \
                   $(wildcard cores/doom/*.h $(DOOM_DIR)/*/*.h $(DOOM_PORT)/*/*.h)
	$(HOST_CC) -Iinclude -fno-strict-aliasing -ffunction-sections -fdata-sections -Wl,--gc-sections \
	    $(doom_flags) -DRG_DOOM_TEST $(filter %.c,$^) -lm -o $@

$(DOOM_DIR)/controls: cores/doom/tests/controls.cpp src/controls.cpp src/module_format.cpp \
                      $(OPENOSC)/src/update/crc32.cpp $(wildcard include/retrogo/*)
	$(HOST_CXX) -std=c++17 -O2 -Wall -Wextra $(HOST_INCLUDES) $(filter %.cpp,$^) -o $@

.PHONY: doom-test
doom-test: $(DOOM_DIR)/smoke $(DOOM_DIR)/controls $(BUILD)/dist/doom.rgc
	$(DOOM_DIR)/controls $(BUILD)/dist/doom.rgc
	$(DOOM_DIR)/smoke "$(DOOM_WAD)" bad
	$(DOOM_DIR)/smoke "$(DOOM_WAD)" play
	$(DOOM_DIR)/smoke "$(DOOM_WAD)" maps
	$(DOOM_DIR)/smoke "$(DOOM_WAD)" demo
	$(DOOM_DIR)/smoke "$(DOOM_WAD)" saves
	$(DOOM_DIR)/smoke "$(DOOM_WAD)" write "$(DOOM_DIR)/test.state"
	$(DOOM_DIR)/smoke "$(DOOM_WAD)" restore "$(DOOM_DIR)/test.state"
endif
