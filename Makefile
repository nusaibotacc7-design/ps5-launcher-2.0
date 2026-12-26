#---------------------------------------------------------------------------------
# Makefile — SwitchLauncher (Nintendo Switch / devkitA64 / libnx / SDL2)
#---------------------------------------------------------------------------------
.SUFFIXES:

ifeq ($(strip $(DEVKITPRO)),)
$(error "Defina DEVKITPRO no ambiente. Ex: export DEVKITPRO=/opt/devkitpro")
endif

SWITCH_RULES := $(if $(wildcard $(DEVKITPRO)/libnx/switch_rules),$(DEVKITPRO)/libnx/switch_rules,$(DEVKITPRO)/switch_rules)
include $(SWITCH_RULES)

#---------------------------------------------------------------------------------
# Configurações do projeto
#---------------------------------------------------------------------------------
TARGET      := SwitchLauncher
TITLE_ID    := 0100000000001000
BUILD       := build
EXEFS_STAGE := $(BUILD)/exefs
EXEFS_DIR   := atmosphere/contents/$(TITLE_ID)
EXEFS_NSP   := $(EXEFS_DIR)/exefs.nsp
NPDM_CONFIG := config/qlaunch.json

APP_TITLE   := SwitchLauncher
APP_AUTHOR  := SwitchLauncher Team
APP_VERSION := 0.1.0

SOURCES     := src
INCLUDES    := src include

#---------------------------------------------------------------------------------
# Arquitetura ARMv8-A (Nintendo Switch) e flags C++17
#---------------------------------------------------------------------------------
ARCH     := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE

PKG_CONFIG := aarch64-none-elf-pkg-config
PKGS       := SDL2_mixer SDL2_ttf SDL2_image sdl2 libcurl jansson freetype2 libpng libjpeg libwebp
PKG_CFLAGS := $(shell $(PKG_CONFIG) --cflags $(PKGS) 2>/dev/null)
PKG_LIBS   := $(shell $(PKG_CONFIG) --libs --static $(PKGS) 2>/dev/null)

ifeq ($(strip $(PKG_LIBS)),)
  LIBS := -lSDL2_mixer -lmpg123 -lopusfile -lopus -lmodplug -lvorbisidec -logg \
          -lSDL2_ttf -lharfbuzz -lbz2 \
          -lSDL2_image -lwebp \
          -lSDL2 -lEGL -lGLESv2 -lglapi -ldrm_nouveau \
          -lcurl -lmbedtls -lmbedx509 -lmbedcrypto \
          -ljansson -lfreetype -lpng -ljpeg -lz -lm -lnx
else
  LIBS := $(PKG_LIBS) -lSDL2_mixer -lSDL2_ttf -lSDL2_image -lSDL2 -lcurl -ljansson -lfreetype -lpng -ljpeg -lwebp -lz -lm -lnx
endif

CFLAGS   := -g -Wall -Wextra -Wno-unused-parameter -O2 -ffunction-sections -fdata-sections \
            $(ARCH) -D__SWITCH__ $(PKG_CFLAGS)
CXXFLAGS := $(CFLAGS) -std=gnu++17
ASFLAGS  := -g $(ARCH)
LDFLAGS  := -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) \
            -Wl,-Map,$(notdir $(OUTPUT)).map -Wl,--gc-sections

#---------------------------------------------------------------------------------
# Coleta recursiva de arquivos em src/ e subpastas
#---------------------------------------------------------------------------------
INC_DIRS := $(foreach dir,$(INCLUDES),$(if $(wildcard $(dir)),$(shell find $(dir) -type d)))
CPPFILES := $(shell find $(SOURCES) -type f -name '*.cpp')
CFILES   := $(shell find $(SOURCES) -type f -name '*.c')
SFILES   := $(shell find $(SOURCES) -type f -name '*.s')

ifeq ($(strip $(CPPFILES)$(CFILES)),)
$(error "Nenhum arquivo .cpp ou .c encontrado em src/")
endif

OFILES := $(patsubst %.cpp,$(BUILD)/%.o,$(CPPFILES)) \
          $(patsubst %.c,$(BUILD)/%.o,$(CFILES)) \
          $(patsubst %.s,$(BUILD)/%.o,$(SFILES))

INCLUDE_FLAGS := $(foreach dir,$(INC_DIRS),-I$(CURDIR)/$(dir)) \
                 -I$(PORTLIBS)/include \
                 -I$(LIBNX)/include

LIBPATHS := -L$(PORTLIBS)/lib -L$(LIBNX)/lib

export OUTPUT  := $(CURDIR)/$(TARGET)
export VPATH   := $(CURDIR)
export LD      := $(CXX)
export DEPSDIR := $(CURDIR)/$(BUILD)

#---------------------------------------------------------------------------------
# Alvos principais
#---------------------------------------------------------------------------------
.PHONY: all nro exefs clean rebuild

all: nro exefs

nro: $(OUTPUT).nro

exefs: $(EXEFS_NSP)

rebuild: clean all

#---------------------------------------------------------------------------------
# Compilação de objetos
#---------------------------------------------------------------------------------
$(BUILD)/%.o: %.cpp
	@mkdir -p $(dir $@)
	@echo "[CXX] $<"
	@$(CXX) $(CXXFLAGS) $(INCLUDE_FLAGS) -MMD -MP -MF $(@:.o=.d) -c $< -o $@

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	@echo "[CC ] $<"
	@$(CC) $(CFLAGS) $(INCLUDE_FLAGS) -MMD -MP -MF $(@:.o=.d) -c $< -o $@

$(BUILD)/%.o: %.s
	@mkdir -p $(dir $@)
	@echo "[AS ] $<"
	@$(CC) $(ASFLAGS) -c $< -o $@

#---------------------------------------------------------------------------------
# Linkagem ELF, geração de .nro e empacotamento exefs.nsp (qlaunch)
#---------------------------------------------------------------------------------
$(OUTPUT).elf: $(OFILES)
	@echo "[LD ] $@"
	@$(LD) $(LDFLAGS) $(OFILES) $(LIBPATHS) $(LIBS) -o $@

$(OUTPUT).nacp:
	@echo "[NACP] $@"
	@nacptool --create "$(APP_TITLE)" "$(APP_AUTHOR)" "$(APP_VERSION)" $@

$(OUTPUT).nro: $(OUTPUT).elf $(OUTPUT).nacp
	@echo "[NRO] $@"
	@elf2nro $< $@ --nacp=$(OUTPUT).nacp

$(EXEFS_NSP): $(OUTPUT).elf $(NPDM_CONFIG)
	@echo "[EXEFS] Empacotando $@"
	@rm -rf $(EXEFS_STAGE)
	@mkdir -p $(EXEFS_STAGE) $(EXEFS_DIR)
	@elf2nso $< $(EXEFS_STAGE)/main
	@npdmtool $(NPDM_CONFIG) $(EXEFS_STAGE)/main.npdm
	@build_pfs0 $(EXEFS_STAGE) $@
	@echo "[OK] Gerado: $@"

clean:
	@rm -rf $(BUILD) atmosphere $(OUTPUT).elf $(OUTPUT).nro $(OUTPUT).nacp $(OUTPUT).map

-include $(OFILES:.o=.d)
