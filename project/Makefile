#---------------------------------------------------------------------------------
# Makefile per homebrew 3DS: produce .3dsx (Homebrew Launcher) e .cia (installabile).
# Basato sul template ufficiale devkitPro, con in piu' la regola "cia".
#
#   make         -> .3dsx + .cia
#   make 3dsx    -> solo .3dsx
#   make cia     -> .cia (compila prima il .3dsx se serve)
#   make clean   -> rimuove build/ e gli eseguibili
#---------------------------------------------------------------------------------
.SUFFIXES:

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITARM)/3ds_rules

#---------------------------------------------------------------------------------
# Informazioni sull'app: lette da meta/Software-Manifest (CHIAVE = valore).
# Per cambiare nome, autore o ID dell'app modifica quel file, non questo.
#---------------------------------------------------------------------------------
MANIFEST := $(TOPDIR)/meta/Software-Manifest

ifeq ($(wildcard $(MANIFEST)),)
$(error Manifest non trovato: $(MANIFEST))
endif

# $(call manifest,CHIAVE): valore della chiave. Ignora righe vuote e commenti
# (righe che iniziano con # oppure " # ..." a fine riga), accetta spazi attorno
# a "=" e terminatori di riga Windows (CRLF).
manifest = $(strip $(shell sed -n -e 's/\r$$//' -e 's/[[:space:]][[:space:]]*\#.*$$//' -e 's/^[[:space:]]*$(1)[[:space:]]*=[[:space:]]*//p' "$(MANIFEST)" | tail -n 1))

TARGET           := $(call manifest,NAME)
APP_TITLE        := $(call manifest,TITLE)
APP_DESCRIPTION  := $(call manifest,DESCRIPTION)
APP_AUTHOR       := $(call manifest,AUTHOR)
APP_PRODUCT_CODE := $(call manifest,PRODUCT_CODE)
APP_UNIQUE_ID    := $(call manifest,UNIQUE_ID)
APP_VERSION      := $(or $(call manifest,VERSION),0.1.0)

# Controlli: chiavi obbligatorie e formato dei valori.
$(foreach key,NAME TITLE PRODUCT_CODE UNIQUE_ID,\
  $(if $(call manifest,$(key)),,$(error Software-Manifest: manca la chiave $(key))))
ifneq ($(words $(TARGET)),1)
$(error Software-Manifest: NAME non puo' contenere spazi ("$(TARGET)"))
endif
ifeq ($(shell echo "$(APP_PRODUCT_CODE)" | grep -Eq '^CTR-[A-Z]-[A-Z0-9]{4}$$' && echo ok),)
$(error Software-Manifest: PRODUCT_CODE "$(APP_PRODUCT_CODE)" non valido, formato atteso CTR-H-XXXX)
endif
# 0x00300 = 768, 0xF7FFF = 1015807
UNIQUE_ID_DEC := $(shell echo "$(APP_UNIQUE_ID)" | grep -Eq '^0[xX][0-9A-Fa-f]{1,5}$$' && printf '%d' "$(APP_UNIQUE_ID)")
ifeq ($(shell [ "$(UNIQUE_ID_DEC)" -ge 768 ] 2>/dev/null && [ "$(UNIQUE_ID_DEC)" -le 1015807 ] && echo ok),)
$(error Software-Manifest: UNIQUE_ID "$(APP_UNIQUE_ID)" non valido, serve un valore esadecimale fra 0x00300 e 0xF7FFF)
endif

# VERSION: MAGGIORE.MINORE.PATCH, limiti di makerom 63.63.15
ifeq ($(shell echo "$(APP_VERSION)" | grep -Eq '^[0-9]+\.[0-9]+\.[0-9]+$$' && echo ok),)
$(error Software-Manifest: VERSION "$(APP_VERSION)" non valida, formato atteso MAGGIORE.MINORE.PATCH)
endif
VERSION_PARTS := $(subst ., ,$(APP_VERSION))
VERSION_MAJOR := $(word 1,$(VERSION_PARTS))
VERSION_MINOR := $(word 2,$(VERSION_PARTS))
VERSION_MICRO := $(word 3,$(VERSION_PARTS))
ifeq ($(shell [ $(VERSION_MAJOR) -le 63 ] && [ $(VERSION_MINOR) -le 63 ] && [ $(VERSION_MICRO) -le 15 ] && echo ok),)
$(error Software-Manifest: VERSION "$(APP_VERSION)" fuori limite, massimo 63.63.15)
endif

# Risorse per il menu HOME
ICON            :=  meta/icon.png       # 48x48
BANNER_IMAGE    :=  meta/banner.png     # 256x128
BANNER_AUDIO    :=  meta/banner.wav     # max ~3 secondi
RSF             :=  meta/app.rsf

#---------------------------------------------------------------------------------
# Cartelle
#---------------------------------------------------------------------------------
BUILD       :=  build
SOURCES     :=  source
DATA        :=  data
INCLUDES    :=  include
GRAPHICS    :=  gfx
GFXBUILD    :=  $(BUILD)
ROMFS       :=  romfs

#---------------------------------------------------------------------------------
# Opzioni di compilazione
#---------------------------------------------------------------------------------
ARCH    :=  -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft

CFLAGS  :=  -g -Wall -O2 -mword-relocations \
            -ffunction-sections \
            $(ARCH)

CFLAGS  +=  $(INCLUDE) -D__3DS__ -DAPP_VERSION=\"$(APP_VERSION)\"

CXXFLAGS    := $(CFLAGS) -fno-rtti -fno-exceptions -std=gnu++17

ASFLAGS :=  -g $(ARCH)
LDFLAGS =   -specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)

LIBS    := -lcitro2d -lcitro3d -ljansson -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lz -lctru -lm

LIBDIRS := $(PORTLIBS) $(CTRULIB)

#---------------------------------------------------------------------------------
# Da qui in poi di solito non serve modificare nulla
#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT   :=  $(CURDIR)/$(TARGET)
export TOPDIR   :=  $(CURDIR)

export VPATH    :=  $(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
            $(foreach dir,$(GRAPHICS),$(CURDIR)/$(dir)) \
            $(foreach dir,$(DATA),$(CURDIR)/$(dir))

export DEPSDIR  :=  $(CURDIR)/$(BUILD)

CFILES      :=  $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES    :=  $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES      :=  $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
PICAFILES   :=  $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.v.pica)))
SHLISTFILES :=  $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.shlist)))
GFXFILES    :=  $(foreach dir,$(GRAPHICS),$(notdir $(wildcard $(dir)/*.t3s)))
BINFILES    :=  $(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))

ifeq ($(strip $(CPPFILES)),)
    export LD   :=  $(CC)
else
    export LD   :=  $(CXX)
endif

ifeq ($(GFXBUILD),$(BUILD))
export T3XFILES :=  $(GFXFILES:.t3s=.t3x)
else
export ROMFS_T3XFILES   :=  $(patsubst %.t3s, $(GFXBUILD)/%.t3x, $(GFXFILES))
export T3XHFILES        :=  $(patsubst %.t3s, $(BUILD)/%.h, $(GFXFILES))
endif

export OFILES_SOURCES   :=  $(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)

export OFILES_BIN   :=  $(addsuffix .o,$(BINFILES)) \
            $(PICAFILES:.v.pica=.shbin.o) $(SHLISTFILES:.shlist=.shbin.o) \
            $(addsuffix .o,$(T3XFILES))

export OFILES := $(OFILES_BIN) $(OFILES_SOURCES)

export HFILES   :=  $(PICAFILES:.v.pica=_shbin.h) $(SHLISTFILES:.shlist=_shbin.h) \
            $(addsuffix .h,$(subst .,_,$(BINFILES))) \
            $(GFXFILES:.t3s=.h)

export INCLUDE  :=  $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
            $(foreach dir,$(LIBDIRS),-I$(dir)/include) \
            -I$(CURDIR)/$(BUILD)

export LIBPATHS :=  $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

export _3DSXDEPS    :=  $(OUTPUT).smdh
export APP_ICON     :=  $(TOPDIR)/$(strip $(ICON))
export _3DSXFLAGS   +=  --smdh=$(CURDIR)/$(TARGET).smdh

ifneq ($(ROMFS),)
    export _3DSXFLAGS += --romfs=$(CURDIR)/$(ROMFS)
    MAKEROM_ROMFS := -DAPP_ROMFS=$(CURDIR)/$(ROMFS)
endif

.PHONY: all 3dsx cia clean

#---------------------------------------------------------------------------------
all: 3dsx cia

3dsx: $(BUILD) $(GFXBUILD) $(DEPSDIR) $(ROMFS_T3XFILES) $(T3XHFILES)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

$(BUILD):
	@mkdir -p $@

ifneq ($(GFXBUILD),$(BUILD))
$(GFXBUILD):
	@mkdir -p $@
endif

ifneq ($(DEPSDIR),$(BUILD))
$(DEPSDIR):
	@mkdir -p $@
endif

#---------------------------------------------------------------------------------
# .cia: icona e banner con bannertool, pacchetto con makerom
#---------------------------------------------------------------------------------
cia: 3dsx
	@bannertool makebanner -i "$(strip $(BANNER_IMAGE))" -a "$(strip $(BANNER_AUDIO))" -o $(BUILD)/banner.bnr >/dev/null
	@bannertool makesmdh -s "$(APP_TITLE)" -l "$(APP_DESCRIPTION)" -p "$(APP_AUTHOR)" \
		-i "$(strip $(ICON))" -o $(BUILD)/icon.smdh >/dev/null
	@makerom -f cia -o $(TARGET).cia -target t -exefslogo \
		-elf $(TARGET).elf -rsf "$(strip $(RSF))" \
		-icon $(BUILD)/icon.smdh -banner $(BUILD)/banner.bnr \
		-DAPP_TITLE="$(TARGET)" -DAPP_PRODUCT_CODE="$(APP_PRODUCT_CODE)" \
		-DAPP_UNIQUE_ID="$(APP_UNIQUE_ID)" $(MAKEROM_ROMFS) \
		-major $(VERSION_MAJOR) -minor $(VERSION_MINOR) -micro $(VERSION_MICRO)
	@echo built ... $(TARGET).cia

#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).3dsx $(OUTPUT).smdh $(TARGET).elf $(TARGET).cia $(GFXBUILD)

#---------------------------------------------------------------------------------
$(GFXBUILD)/%.t3x   $(BUILD)/%.h    :   %.t3s
	@echo $(notdir $<)
	@tex3ds -i $< -H $(BUILD)/$*.h -d $(DEPSDIR)/$*.d -o $(GFXBUILD)/$*.t3x

#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------
# Regole eseguite dentro build/
#---------------------------------------------------------------------------------
$(OUTPUT).3dsx  :   $(OUTPUT).elf $(_3DSXDEPS)

# Rigenera l'icona (titolo, descrizione, autore) quando cambia il manifest.
$(OUTPUT).smdh  :   $(MANIFEST)

$(OFILES_SOURCES) : $(HFILES)

$(OUTPUT).elf   :   $(OFILES)

%.bin.o %_bin.h :   %.bin
	@echo $(notdir $<)
	@$(bin2o)

.PRECIOUS   :   %.t3x %.shbin

%.t3x.o %_t3x.h :   %.t3x
	$(SILENTMSG) $(notdir $<)
	$(bin2o)

%.shbin.o %_shbin.h : %.shbin
	$(SILENTMSG) $(notdir $<)
	$(bin2o)

-include $(DEPSDIR)/*.d

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------
