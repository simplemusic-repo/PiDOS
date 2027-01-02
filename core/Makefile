# The emulator core as one object file: 86Box, its C library and core/*.c.
# Called by scripts/build-kernel.sh in the build folder (ROOT, BOX, PREFIX).
B	= $(BOX)/src
SRCS	= $(shell cat $(ROOT)/core/sources.txt)
OWN	= m_pidos core plat stubs stubs_pi glue settings menu folder image turbo font8x16 lines bios hdmi pad fastmem midiout netcard
GEN	= machine_table vid_table sound network
OBJS	= $(addsuffix .o,$(SRCS)) $(OWN:%=own_%.o) $(GEN:%=gen_%.o)
ENTRY	= pidos_core_init pidos_core_run pidos_fast_abort pidos_is_code pidos_fast_plain writelookup2 pidos_core_speed pidos_core_load pidos_core_mhz pidos_core_like pidos_core_perf pidos_measure pidos_pi_speed pidos_ram_max hdmi_limit pidos_mouse keyboard_input \
	  menu_key menu_is_open menu_draw menu_dirty menu_ask_rate core_save options options_load options_save hdmi_lines hdmi_lowest menu_ask_follow pidos_core_refresh pidos_in_use pidos_folder_mounts pad_set pad_source pad_set_source pad_input pad_set_name pad_poll pad_held pad_there pidos_font pidos_net pidos_font_state

INCLUDE	= -I$(ROOT)/core/include -Iinclude -I$(B)/include -I$(B)/cpu -I$(B)/cpu/softfloat3e -I$(B)/codegen \
	  -I$(B)/cdrom -I$(B)/utils -I$(ROOT)/core -I$(B)/machine -I$(B)/sound -I$(B)/video
FLAGS	= -O2 -mcpu=$(CPU) -mno-outline-atomics -ffixed-x18 -fcommon -ffunction-sections -fdata-sections -fno-strict-aliasing \
	  -D_GNU_SOURCE -D__unix__ "-Dposix_fallocate(f,a,b)=ftruncate(f,b)" -Dtimegm=mktime -DUSE_DYNAREC -DRELEASE_BUILD -DHAVE_CONFIG_H $(INCLUDE) \
	  $(if $(filter cortex-a53,$(CPU)),-DPIDOS_A53) -MMD -MP
CXX11	= -std=gnu++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics

core.o: $(OBJS) $(ROOT)/core/Makefile
	$(PREFIX)g++ -nostartfiles -nodefaultlibs -r -o core-all.o $(OBJS) -Wl,--gc-sections $(ENTRY:%=-Wl,-u,%) \
		-Wl,--wrap=_svfprintf_r -Wl,--wrap=_vfprintf_r -Wl,--wrap=__multf3 -Wl,--start-group -lstdc++ -lc -lm -lgcc -Wl,--end-group
	$(PREFIX)objcopy $(ENTRY:%=--keep-global-symbol=%) core-all.o $@

$(OBJS): | gen/done
gen/done: $(ROOT)/scripts/gen-tables.py $(ROOT)/core/machine_entry.inc $(B)/machine/machine_table.c $(B)/video/vid_table.c $(B)/sound/sound.c $(B)/network/network.c
	python3 $(ROOT)/scripts/gen-tables.py $(B) gen
	mkdir -p include/86box
	python3 $(ROOT)/scripts/gen-version.py $(B)/include/86box/version.h.in include/86box/version.h
	touch $@

$(filter %.c.o,$(OBJS)): %.c.o: $(B)/%.c
	@mkdir -p $(dir $@)
	$(PREFIX)gcc -std=gnu11 -w $(FLAGS) -c $< -o $@
$(filter %.cc.o,$(OBJS)): %.cc.o: $(B)/%.cc
	@mkdir -p $(dir $@)
	$(PREFIX)g++ $(CXX11) -w $(FLAGS) -c $< -o $@
$(filter %.cpp.o,$(OBJS)): %.cpp.o: $(B)/%.cpp
	@mkdir -p $(dir $@)
	$(PREFIX)g++ $(CXX11) -w $(FLAGS) -c $< -o $@
own_%.o: $(ROOT)/core/%.c $(wildcard $(ROOT)/core/*.h) $(ROOT)/VERSION
	$(PREFIX)gcc -std=gnu11 -Wall $(FLAGS) -fno-common -DPIDOS_VERSION=\"$(VERSION)\" -c $< -o $@
gen_%.o: gen/done
	$(PREFIX)gcc -std=gnu11 -w $(FLAGS) -c gen/$*.c -o $@

# what each was made from: a changed header makes all that use it new
%.d: ;
-include $(OBJS:.o=.d)

# X18 points at the PC's memory (fastmem.c): nothing here takes it, and what the
# C library compiled does is wrapped (stubs_pi.c). The handler of the faults keeps
# its hands off the SIMD registers, which the compiled code holds values in.
own_fastmem.o: FLAGS += -mgeneral-regs-only
