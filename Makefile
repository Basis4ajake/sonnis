#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

# `make test` runs the host test suite (tests/) with the PC's own compiler.
# It needs no devkitARM, so it is handled before the toolchain check below.
ifneq ($(filter test,$(MAKECMDGOALS)),)
ifneq ($(MAKECMDGOALS),test)
$(error run "make test" on its own, not together with other targets)
endif
.PHONY: test
test:
	@$(MAKE) --no-print-directory -C tests
else

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITARM)/3ds_rules

#---------------------------------------------------------------------------------
# TARGET is the name of the output
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# DATA is a list of directories containing data files
# INCLUDES is a list of directories containing header files
# GRAPHICS is a list of directories containing graphics files
# GFXBUILD is the directory where converted graphics files will be placed
#   If set to $(BUILD), it will statically link in the converted
#   files as if they were data files.
#
# NO_SMDH: if set to anything, no SMDH file is generated.
# ROMFS is the directory which contains the RomFS, relative to the Makefile (Optional)
# APP_TITLE is the name of the app stored in the SMDH file (Optional)
# APP_DESCRIPTION is the description of the app stored in the SMDH file (Optional)
# APP_AUTHOR is the author of the app stored in the SMDH file (Optional)
# ICON is the filename of the icon (.png), relative to the project folder.
#   If not set, it attempts to use one of the following (in this order):
#     - <Project name>.png
#     - icon.png
#     - <libctru folder>/default_icon.png
#---------------------------------------------------------------------------------
# make        -> release build (sonnis.3dsx): no Wi-Fi upload/crash-dump endpoints
# make DEV=1  -> dev build (sonnis-dev.3dsx): adds PUT /install, /sounds, /dumps.
# Separate TARGET and BUILD dirs so switching modes never reuses stale objects.
DEV		?=	0
ifeq ($(DEV),1)
TARGET		:=	sonnis-dev
BUILD		:=	build-dev
else
TARGET		:=	sonnis
BUILD		:=	build
endif
SOURCES		:=	source source/third_party
DATA		:=	data
INCLUDES	:=	include
GRAPHICS	:=	gfx
#GFXBUILD	:=	$(BUILD)
GFXBUILD	:=	$(BUILD)
APP_TITLE	:=	Sonnis
APP_DESCRIPTION	:=	Sonos remote for 2DS/3DS
APP_AUTHOR	:=	Sonnis project
VERSION		:=	1.1.0
ifeq ($(DEV),1)
APP_TITLE	:=	Sonnis (dev)
VERSION		:=	$(VERSION)-dev
endif

#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------
ARCH	:=	-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft

CFLAGS	:=	-g -Wall -Wextra -Wno-unused-parameter -O2 -std=gnu11 -mword-relocations \
			-ffunction-sections \
			$(ARCH)

CFLAGS	+=	$(INCLUDE) -D__3DS__ -DAPP_VERSION=\"$(VERSION)\"
ifeq ($(DEV),1)
CFLAGS	+=	-DSONNIS_DEV
endif
# make SOUND=1: Ozzy sound bites (needs DSP firmware on the SD). Off for now,
# so public builds don't include or mention the feature. Run `make clean`
# when toggling it: object files don't track flags.
ifeq ($(SOUND),1)
CFLAGS	+=	-DSONNIS_SOUND
endif

CXXFLAGS	:= $(CFLAGS) -fno-rtti -fno-exceptions -std=gnu++11

ASFLAGS	:=	-g $(ARCH)
LDFLAGS	=	-specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)

# curl + mbedTLS + zlib (devkitPro 3ds-portlibs): the update check only.
LIBS	:= -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lz -lcitro2d -lcitro3d -lctru -lm

#---------------------------------------------------------------------------------
# list of directories containing libraries, this must be the top level containing
# include and lib
#---------------------------------------------------------------------------------
LIBDIRS	:= $(PORTLIBS) $(CTRULIB)


#---------------------------------------------------------------------------------
# no real need to edit anything past this point unless you need to add additional
# rules for different file extensions
#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export TOPDIR	:=	$(CURDIR)

export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
			$(foreach dir,$(GRAPHICS),$(CURDIR)/$(dir)) \
			$(foreach dir,$(DATA),$(CURDIR)/$(dir))

export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
PICAFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.v.pica)))
SHLISTFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.shlist)))
GFXFILES	:=	$(foreach dir,$(GRAPHICS),$(notdir $(wildcard $(dir)/*.t3s)))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))

#---------------------------------------------------------------------------------
# use CXX for linking C++ projects, CC for standard C
#---------------------------------------------------------------------------------
ifeq ($(strip $(CPPFILES)),)
#---------------------------------------------------------------------------------
	export LD	:=	$(CC)
#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------
	export LD	:=	$(CXX)
#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------

export T3XFILES		:=	$(GFXFILES:.t3s=.t3x)

export OFILES_SOURCES 	:=	$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)

export OFILES_BIN	:=	$(addsuffix .o,$(BINFILES)) \
			$(PICAFILES:.v.pica=.shbin.o) $(SHLISTFILES:.shlist=.shbin.o) \
			$(if $(filter $(BUILD),$(GFXBUILD)),$(addsuffix .o,$(T3XFILES)))

export OFILES := $(OFILES_BIN) $(OFILES_SOURCES)

export HFILES	:=	$(PICAFILES:.v.pica=_shbin.h) $(SHLISTFILES:.shlist=_shbin.h) \
			$(addsuffix .h,$(subst .,_,$(BINFILES))) \
			$(GFXFILES:.t3s=.h)

export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
			$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
			-I$(CURDIR)/$(BUILD)

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

export _3DSXDEPS	:=	$(if $(NO_SMDH),,$(OUTPUT).smdh)

ifeq ($(strip $(ICON)),)
	icons := $(wildcard *.png)
	ifneq (,$(findstring $(TARGET).png,$(icons)))
		export APP_ICON := $(TOPDIR)/$(TARGET).png
	else
		ifneq (,$(findstring icon.png,$(icons)))
			export APP_ICON := $(TOPDIR)/icon.png
		endif
	endif
else
	export APP_ICON := $(TOPDIR)/$(ICON)
endif

ifeq ($(strip $(NO_SMDH)),)
	export _3DSXFLAGS += --smdh=$(CURDIR)/$(TARGET).smdh
endif

ifneq ($(ROMFS),)
	export _3DSXFLAGS += --romfs=$(CURDIR)/$(ROMFS)
endif

.PHONY: all clean cia dist print-version verify-release

#---------------------------------------------------------------------------------
all:
	@mkdir -p $(BUILD) $(GFXBUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr build build-dev sonnis.3dsx sonnis.smdh sonnis.elf sonnis-dev.3dsx sonnis-dev.smdh sonnis-dev.elf sonnis.cia dist

#---------------------------------------------------------------------------------
# cia: installable title with a Home Menu icon and banner (release build only).
# Needs makerom + bannertool in tools/bin (sh tools/get_ctr_tools.sh). Reuses
# the SMDH from the 3dsx build as the icon; banner art lives in meta/.
CTRTOOLS	:=	$(CURDIR)/tools/bin
VERSION_PARTS	:=	$(subst ., ,$(firstword $(subst -, ,$(VERSION))))

cia:
ifeq ($(DEV),1)
	$(error cia packages the release build; run it without DEV=1)
endif
	@test -x $(CTRTOOLS)/makerom -a -x $(CTRTOOLS)/bannertool || \
		{ echo "missing makerom/bannertool: run sh tools/get_ctr_tools.sh" >&2; exit 1; }
	@$(MAKE) --no-print-directory all
	@$(CTRTOOLS)/bannertool makebanner -i meta/banner.png -a meta/banner.wav -o $(BUILD)/banner.bnr >/dev/null
	@$(CTRTOOLS)/makerom -f cia -o $(TARGET).cia -target t -exefslogo \
		-elf $(TARGET).elf -rsf meta/sonnis.rsf -icon $(TARGET).smdh -banner $(BUILD)/banner.bnr \
		-major $(word 1,$(VERSION_PARTS)) -minor $(word 2,$(VERSION_PARTS)) -micro $(word 3,$(VERSION_PARTS)) \
		-DVERSION_MAJOR=$(word 1,$(VERSION_PARTS))
	@echo built ... $(TARGET).cia

#---------------------------------------------------------------------------------
# dist: release zip laid out like the SD card, so users can extract it to the
# card's root. Release builds only: a dev build must never be published.
dist:
ifeq ($(DEV),1)
	$(error dist packages the release build; run it without DEV=1)
endif
	@$(MAKE) --no-print-directory all
	@rm -rf dist && mkdir -p dist/stage/3ds/sonnis
	@cp $(TARGET).3dsx dist/stage/3ds/sonnis/
	@cp README.md LICENSE THIRD_PARTY_NOTICES.md dist/stage/
	@cd dist/stage && zip -qr ../sonnis-$(VERSION).zip .
	@rm -rf dist/stage
	@echo built ... dist/sonnis-$(VERSION).zip

print-version:
	@echo $(VERSION)

# verify-release: checks the .3dsx, .cia and ZIP for dev-only or sound code
# (tools/verify_release.py). Run after `make cia` and `make dist`.
verify-release:
	@python3 -I tools/verify_release.py --version $(VERSION) $(TARGET).3dsx $(TARGET).cia dist/sonnis-$(VERSION).zip


#---------------------------------------------------------------------------------
else

#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
$(OUTPUT).3dsx	:	$(OUTPUT).elf $(_3DSXDEPS)

$(OFILES_SOURCES) : $(HFILES)

$(OUTPUT).elf	:	$(OFILES)

#---------------------------------------------------------------------------------
# you need a rule like this for each extension you use as binary data
#---------------------------------------------------------------------------------
%.bin.o	%_bin.h :	%.bin
#---------------------------------------------------------------------------------
	@echo $(notdir $<)
	@$(bin2o)

#---------------------------------------------------------------------------------
.PRECIOUS	:	%.t3x
%.t3x.o	%_t3x.h :	%.t3x
#---------------------------------------------------------------------------------
	@$(bin2o)

#---------------------------------------------------------------------------------
# rules for assembling GPU shaders
#---------------------------------------------------------------------------------
define shader-as
	$(eval CURBIN := $*.shbin)
	$(eval DEPSFILE := $(DEPSDIR)/$*.shbin.d)
	echo "$(CURBIN).o: $< $1" > $(DEPSFILE)
	echo "extern const u8" `(echo $(CURBIN) | sed -e 's/^\([0-9]\)/_\1/' | tr . _)`"_end[];" > `(echo $(CURBIN) | tr . _)`.h
	echo "extern const u8" `(echo $(CURBIN) | sed -e 's/^\([0-9]\)/_\1/' | tr . _)`"[];" >> `(echo $(CURBIN) | tr . _)`.h
	echo "extern const u32" `(echo $(CURBIN) | sed -e 's/^\([0-9]\)/_\1/' | tr . _)`_size";" >> `(echo $(CURBIN) | tr . _)`.h
	picasso -o $(CURBIN) $1
	bin2s $(CURBIN) | $(AS) -o $*.shbin.o
endef

%.shbin.o %_shbin.h : %.v.pica %.g.pica
	@echo $(notdir $^)
	@$(call shader-as,$^)

%.shbin.o %_shbin.h : %.v.pica
	@echo $(notdir $<)
	@$(call shader-as,$<)

%.shbin.o %_shbin.h : %.shlist
	@echo $(notdir $<)
	@$(call shader-as,$(foreach file,$(shell cat $<),$(dir $<)$(file)))

#---------------------------------------------------------------------------------
%.t3x	%.h	:	%.t3s
#---------------------------------------------------------------------------------
	@echo $(notdir $<)
	@tex3ds -i $< -H $*.h -d $*.d -o $(TOPDIR)/$(GFXBUILD)/$*.t3x

-include $(DEPSDIR)/*.d

#---------------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------------

endif # not "make test"
