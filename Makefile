#---------------------------------------------------------------------------------
# Hexbound Legends for GameCube. Builds hexbound.dol
# Needs devkitPPC and libogc2 (devkitPro). The GitHub build does all of this for you.
#---------------------------------------------------------------------------------
.SUFFIXES:

ifeq ($(strip $(DEVKITPPC)),)
$(error "DEVKITPPC is not set. Use the GitHub build or the Docker command in README.md")
endif

# libogc2: the Broadband Adapter and WIZnet-based adapters (ETH2GC), SD2SP2
include $(DEVKITPRO)/libogc2/gamecube_rules

TARGET		:=	hexbound
BUILD		:=	build
SOURCES		:=	source source/net source/rules
INCLUDES	:=	source

# -ffp-contract=off: no fused multiply-adds, so the rules and the bots work out
# every number exactly as the PC game does (the games stay the same over the network)
CFLAGS	= -g -O2 -Wall -Wno-unused -Wno-misleading-indentation -ffp-contract=off -ffunction-sections -fdata-sections $(MACHDEP) $(INCLUDE) -DHW_DOL
CXXFLAGS	=	$(CFLAGS)
# The drawing code may use fast float maths: it only feeds the GPU, and a last-bit
# difference changes nothing you can see. The rules (source/rules) and the network code
# keep exact IEEE maths, so the game stays in step with the PC/Mac app's results.
board3d.o gfx.o dice3d.o assets.o: CFLAGS += -ffast-math -ffp-contract=fast
LDFLAGS	=	-g $(MACHDEP) -Wl,--gc-sections -Wl,-Map,$(notdir $@).map

# libfat reads the SD card, libbba is the network adapter, libaesnd plays the sound; all before libogc
LIBS	:=	-lfat -lbba -laesnd -logc -lm
LIBDIRS	:=	$(PORTLIBS)

ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------
export OUTPUT	:=	$(CURDIR)/$(TARGET)
export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
export LD	:=	$(CC)
export OFILES	:=	$(CFILES:.c=.o)

export INCLUDE	:=	$(foreach dir,$(INCLUDES), -I$(CURDIR)/$(dir)) \
			-I$(CURDIR)/source/net -I$(CURDIR)/source/rules \
			$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
			-I$(CURDIR)/$(BUILD) -I$(LIBOGC_INC)
export LIBPATHS	:=	-L$(LIBOGC_LIB) $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

.PHONY: $(BUILD) clean package
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(OUTPUT).elf $(OUTPUT).dol package

# the folder for the SD card's apps folder
package: $(BUILD)
	@mkdir -p package/hexbound
	@cp $(OUTPUT).dol package/hexbound/default.dol
	@cp dist/opening.bnr dist/hexbound.dat package/hexbound/

#---------------------------------------------------------------------------------
else

DEPENDS	:=	$(OFILES:.o=.d)

$(OUTPUT).dol: $(OUTPUT).elf
$(OUTPUT).elf: $(OFILES)

-include $(DEPENDS)

#---------------------------------------------------------------------------------
endif
