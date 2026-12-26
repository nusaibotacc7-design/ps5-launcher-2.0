export interface ToolchainConfig {
  projectName: string;
  author: string;
  version: string;
  titleId: string;
  branch: string;
  stackSize: string;
  poolPartition: '0' | '1' | '2';
  enableReleases: boolean;
  includeStateMachine: boolean;
  usePkgConfig: boolean;
}

export interface GeneratedFile {
  path: string;
  language: 'yaml' | 'makefile' | 'json' | 'cpp' | 'markdown' | 'gitignore';
  category: 'ci' | 'build' | 'config' | 'source' | 'docs';
  summary: string;
  content: string;
}

export const DEFAULT_CONFIG: ToolchainConfig = {
  projectName: 'SwitchLauncher',
  author: 'SwitchLauncher Team',
  version: '0.1.0',
  titleId: '0100000000001000',
  branch: 'main',
  stackSize: '0x00100000',
  poolPartition: '1',
  enableReleases: true,
  includeStateMachine: true,
  usePkgConfig: true,
};

function sanitizeTarget(name: string): string {
  const cleaned = name.trim().replace(/[^a-zA-Z0-9_-]/g, '');
  return cleaned || 'SwitchLauncher';
}

function sanitizeTitleId(id: string): string {
  const cleaned = id.trim().replace(/^0x/i, '').replace(/[^a-fA-F0-9]/g, '').toUpperCase();
  if (cleaned.length === 16) return cleaned;
  return '0100000000001000';
}

function sanitizeStackSize(size: string): string {
  const trimmed = size.trim();
  if (/^0x[0-9a-fA-F]+$/.test(trimmed)) return trimmed;
  return '0x00100000';
}

export function buildWorkflowYml(cfg: ToolchainConfig): string {
  const target = sanitizeTarget(cfg.projectName);
  const titleId = sanitizeTitleId(cfg.titleId);
  const branch = cfg.branch.trim() || 'main';

  const releaseStep = cfg.enableReleases
    ? `
      - name: Compactar pacote qlaunch (atmosphere/contents)
        run: |
          cd dist
          zip -r ../${target}-qlaunch-${titleId}.zip atmosphere/

      - name: Publicar GitHub Release automático
        if: github.event_name == 'push' && (github.ref == 'refs/heads/${branch}' || startsWith(github.ref, 'refs/tags/v'))
        uses: softprops/action-gh-release@v2
        with:
          tag_name: \${{ startsWith(github.ref, 'refs/tags/') && github.ref_name || format('build-{0}', github.run_number) }}
          name: "${target} (\${{ startsWith(github.ref, 'refs/tags/') && github.ref_name || format('Build #{0}', github.run_number) }})"
          body: |
            Compilação automática do **${target}** via devkitPro (\`devkitA64\` + \`libnx\` + \`SDL2\`).

            ### Arquivos incluídos
            - \`${target}.nro\` — Copie para \`sd:/switch/${target}/${target}.nro\` (modo Homebrew / hbmenu).
            - \`${target}-qlaunch-${titleId}.zip\` — Extraia na raiz do cartão SD para gerar \`sd:/atmosphere/contents/${titleId}/exefs.nsp\` (substituto do Menu HOME / qlaunch).

            **Commit:** \`\${{ github.sha }}\`
          draft: false
          prerelease: \${{ !startsWith(github.ref, 'refs/tags/') }}
          files: |
            ${target}.nro
            ${target}-qlaunch-${titleId}.zip`
    : '';

  const permissionsBlock = cfg.enableReleases
    ? `
permissions:
  contents: write
`
    : '';

  return `name: Build ${target} (Nintendo Switch)

on:
  push:
    branches: [ "${branch}" ]
    tags: [ "v*" ]
  pull_request:
    branches: [ "${branch}" ]
  workflow_dispatch:
${permissionsBlock}
jobs:
  build:
    name: Compilar .nro e exefs.nsp
    runs-on: ubuntu-latest

    container:
      image: devkitpro/devkita64:latest

    env:
      DEVKITPRO: /opt/devkitpro
      DEVKITA64: /opt/devkitpro/devkitA64
      PATH: /opt/devkitpro/devkitA64/bin:/opt/devkitpro/tools/bin:/opt/devkitpro/portlibs/switch/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin

    steps:
      - name: Clonar repositório
        uses: actions/checkout@v4

      - name: Configurar diretório seguro do Git
        run: git config --global --add safe.directory "$GITHUB_WORKSPACE"

      - name: Instalar / verificar dependências SDL2, rede e mídia (dkp-pacman)
        run: |
          dkp-pacman -Syu --noconfirm
          dkp-pacman -S --noconfirm --needed \\
            switch-dev \\
            switch-tools \\
            switch-pkg-config \\
            switch-sdl2 \\
            switch-sdl2_image \\
            switch-sdl2_ttf \\
            switch-sdl2_mixer \\
            switch-curl \\
            switch-jansson \\
            switch-libjpeg-turbo \\
            switch-libpng \\
            switch-freetype
          if ! command -v zip >/dev/null 2>&1; then
            apt-get update -qq && apt-get install -y --no-install-recommends zip
          fi

      - name: Verificar ferramentas de empacotamento
        run: |
          which aarch64-none-elf-g++
          which elf2nso
          which npdmtool
          which build_pfs0
          which aarch64-none-elf-pkg-config

      - name: Compilar ${target}.nro e exefs.nsp (qlaunch)
        run: |
          make clean
          make -j"$(nproc)" all

      - name: Validar arquivos gerados
        run: |
          ls -lh ${target}.nro
          ls -lh dist/atmosphere/contents/${titleId}/exefs.nsp
          test -s ${target}.nro
          test -s dist/atmosphere/contents/${titleId}/exefs.nsp

      - name: Publicar artefato ${target}.nro (Homebrew)
        uses: actions/upload-artifact@v4
        with:
          name: ${target}-nro
          path: ${target}.nro
          if-no-files-found: error
          retention-days: 30

      - name: Publicar artefato exefs.nsp (Atmosphère qlaunch)
        uses: actions/upload-artifact@v4
        with:
          name: ${target}-qlaunch-${titleId}
          path: dist/atmosphere/contents/${titleId}/exefs.nsp
          if-no-files-found: error
          retention-days: 30
${releaseStep}
`;
}

export function buildMakefile(cfg: ToolchainConfig): string {
  const target = sanitizeTarget(cfg.projectName);
  const titleId = sanitizeTitleId(cfg.titleId);
  const author = cfg.author.trim() || 'SwitchLauncher Team';
  const version = cfg.version.trim() || '0.1.0';

  const libsBlock = cfg.usePkgConfig
    ? `PKG_CONFIG := aarch64-none-elf-pkg-config
PKGS       := SDL2_mixer SDL2_image SDL2_ttf sdl2 libcurl jansson freetype2 libpng libjpeg

PKG_CFLAGS := $(shell $(PKG_CONFIG) --cflags $(PKGS) 2>/dev/null)
PKG_LIBS   := $(shell $(PKG_CONFIG) --libs --static $(PKGS) 2>/dev/null)

ifeq ($(strip $(PKG_LIBS)),)
  LIBS := -lSDL2_mixer -lmpg123 -lopusfile -lopus -lmodplug -lvorbisidec -logg \\
          -lSDL2_image -lwebp -lpng -ljpeg \\
          -lSDL2_ttf -lfreetype -lharfbuzz -lbz2 -lz \\
          -lSDL2 -lEGL -lGLESv2 -lglapi -ldrm_nouveau \\
          -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -ljansson \\
          -lnx -lm
else
  LIBS := $(PKG_LIBS) -lnx -lm
endif`
    : `PKG_CFLAGS :=
LIBS := -lSDL2_mixer -lmpg123 -lopusfile -lopus -lmodplug -lvorbisidec -logg \\
        -lSDL2_image -lwebp -lpng -ljpeg \\
        -lSDL2_ttf -lfreetype -lharfbuzz -lbz2 -lz \\
        -lSDL2 -lEGL -lGLESv2 -lglapi -ldrm_nouveau \\
        -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -ljansson \\
        -lnx -lm`;

  return `#---------------------------------------------------------------------------------
# Makefile — ${target} (Nintendo Switch / devkitA64 / libnx / SDL2)
# Gera:
#   1) ${target}.nro (Homebrew / hbmenu)
#   2) dist/atmosphere/contents/${titleId}/exefs.nsp (Substituto qlaunch)
#---------------------------------------------------------------------------------
.SUFFIXES:

ifeq ($(strip $(DEVKITPRO)),)
$(error "Defina a variavel DEVKITPRO no ambiente. Ex: export DEVKITPRO=/opt/devkitpro")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules

#---------------------------------------------------------------------------------
# Metadados do projeto
#---------------------------------------------------------------------------------
TARGET      := ${target}
TITLE_ID    := ${titleId}
BUILD       := build
DIST_DIR    := dist
EXEFS_STAGE := $(BUILD)/exefs_stage
EXEFS_NSP   := $(DIST_DIR)/atmosphere/contents/$(TITLE_ID)/exefs.nsp
NPDM_CONFIG := config/qlaunch.json

# Pastas de código-fonte (suporta subpastas como ui, imagens, rede, audio, sistema)
SOURCES     := src source
INCLUDES    := src source include

APP_TITLE   := ${target}
APP_AUTHOR  := ${author}
APP_VERSION := ${version}

#---------------------------------------------------------------------------------
# Arquitetura e otimização (Nintendo Switch ARMv8-A Cortex-A57)
#---------------------------------------------------------------------------------
ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE

${libsBlock}

CFLAGS   := -g -Wall -Wextra -Wno-unused-parameter -O2 -ffunction-sections -fdata-sections \\
            $(ARCH) -D__SWITCH__ $(PKG_CFLAGS)
CXXFLAGS := $(CFLAGS) -std=gnu++17
ASFLAGS  := -g $(ARCH)
LDFLAGS  := -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) \\
            -Wl,-Map,$(notdir $(OUTPUT)).map -Wl,--gc-sections

#---------------------------------------------------------------------------------
# Descoberta recursiva de arquivos (.cpp, .c, .s) em src/ e source/
#---------------------------------------------------------------------------------
SEARCH_DIRS := $(foreach dir,$(SOURCES),$(if $(wildcard $(dir)),$(dir)))
INC_DIRS    := $(foreach dir,$(INCLUDES),$(if $(wildcard $(dir)),$(shell find $(dir) -type d)))

CPPFILES := $(foreach dir,$(SEARCH_DIRS),$(shell find $(dir) -type f -name '*.cpp'))
CFILES   := $(foreach dir,$(SEARCH_DIRS),$(shell find $(dir) -type f -name '*.c'))
SFILES   := $(foreach dir,$(SEARCH_DIRS),$(shell find $(dir) -type f -name '*.s'))

ifeq ($(strip $(CPPFILES)$(CFILES)),)
$(error "Nenhum arquivo .cpp ou .c encontrado em src/ ou source/")
endif

OFILES := $(patsubst %.cpp,$(BUILD)/%.o,$(CPPFILES)) \\
          $(patsubst %.c,$(BUILD)/%.o,$(CFILES)) \\
          $(patsubst %.s,$(BUILD)/%.o,$(SFILES))

INCLUDE_FLAGS := $(foreach dir,$(INC_DIRS),-I$(CURDIR)/$(dir)) \\
                 -I$(PORTLIBS)/include \\
                 -I$(LIBNX)/include

LIBDIRS  := $(PORTLIBS) $(LIBNX)
LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

export OUTPUT := $(CURDIR)/$(TARGET)
export VPATH  := $(CURDIR)
export LD     := $(CXX)

export DEPSDIR := $(CURDIR)/$(BUILD)

#---------------------------------------------------------------------------------
# Targets principais
#---------------------------------------------------------------------------------
.PHONY: all nro exefs clean rebuild

all: nro exefs

nro: $(OUTPUT).nro

exefs: $(EXEFS_NSP)

rebuild: clean all

#---------------------------------------------------------------------------------
# Regras de compilação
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
# Linkagem ELF -> NRO (via switch_rules) e NSO + NPDM -> exefs.nsp (qlaunch)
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
	@echo "[EXEFS] Gerando $(EXEFS_NSP) para Title ID $(TITLE_ID)"
	@rm -rf $(EXEFS_STAGE)
	@mkdir -p $(EXEFS_STAGE) $(dir $(EXEFS_NSP))
	@elf2nso $< $(EXEFS_STAGE)/main
	@npdmtool $(NPDM_CONFIG) $(EXEFS_STAGE)/main.npdm
	@build_pfs0 $(EXEFS_STAGE) $@
	@echo "[OK] Pacote pronto: $@"

clean:
	@echo "[CLEAN] Removendo arquivos temporários..."
	@rm -rf $(BUILD) $(DIST_DIR) $(OUTPUT).elf $(OUTPUT).nro $(OUTPUT).nacp $(OUTPUT).map *.zip

-include $(OFILES:.o=.d)
`;
}

export function buildQlaunchJson(cfg: ToolchainConfig): string {
  // NPDM META name field has a strict 16-byte limit (15 chars + null terminator)
  const npdmName = sanitizeTarget(cfg.projectName).slice(0, 15);
  const titleIdHex = `0x${sanitizeTitleId(cfg.titleId)}`;
  const stackSize = sanitizeStackSize(cfg.stackSize);
  const poolPartition = Number(cfg.poolPartition);

  const json = {
    name: npdmName,
    title_id: titleIdHex,
    title_id_range_min: titleIdHex,
    title_id_range_max: titleIdHex,
    main_thread_stack_size: stackSize,
    main_thread_priority: 44,
    default_cpu_id: 0,
    version: 0,
    is_retail: true,
    pool_partition: poolPartition,
    is_64_bit: true,
    address_space_type: 3,
    filesystem_access: {
      permissions: '0xFFFFFFFFFFFFFFFF',
    },
    service_access: [
      'acc:u0',
      'acc:u1',
      'acc:su',
      'apm',
      'apm:am',
      'apm:sys',
      'appletAE',
      'audout:u',
      'audren:u',
      'bsd:u',
      'bsdcfg',
      'btdrv',
      'caps:a',
      'caps:c',
      'caps:sc',
      'caps:ss',
      'caps:su',
      'caps:u',
      'es',
      'fatal:u',
      'friends:u',
      'fsp-srv',
      'hid',
      'hid:sys',
      'lbl',
      'ldr:ro',
      'lm',
      'lr',
      'ncm',
      'nifm:a',
      'nifm:u',
      'ns:am2',
      'ns:dev',
      'ns:su',
      'ns:vm',
      'nvdrv',
      'nvdrv:a',
      'nvdrv:s',
      'nvdrv:t',
      'pctl',
      'pctl:a',
      'pctl:r',
      'pctl:s',
      'pdm:ntfy',
      'pdm:qry',
      'pl:u',
      'pm:dmnt',
      'pm:info',
      'pm:shell',
      'psc:m',
      'psm',
      'set',
      'set:sys',
      'sfdnsres',
      'sm:',
      'ssl',
      'time:a',
      'time:s',
      'time:u',
      'vi:m',
      'vi:s',
      'vi:u',
      'wlan:inf',
    ],
    service_host: [],
    kernel_capabilities: [
      {
        type: 'kernel_flags',
        value: {
          highest_thread_priority: 63,
          lowest_thread_priority: 24,
          lowest_cpu_id: 0,
          highest_cpu_id: 3,
        },
      },
      {
        type: 'syscalls',
        value: {
          svcSetHeapSize: '0x01',
          svcSetMemoryPermission: '0x02',
          svcSetMemoryAttribute: '0x03',
          svcMapMemory: '0x04',
          svcUnmapMemory: '0x05',
          svcQueryMemory: '0x06',
          svcExitProcess: '0x07',
          svcCreateThread: '0x08',
          svcStartThread: '0x09',
          svcExitThread: '0x0A',
          svcSleepThread: '0x0B',
          svcGetThreadPriority: '0x0C',
          svcSetThreadPriority: '0x0D',
          svcGetThreadCoreMask: '0x0E',
          svcSetThreadCoreMask: '0x0F',
          svcGetCurrentProcessorNumber: '0x10',
          svcSignalEvent: '0x11',
          svcClearEvent: '0x12',
          svcMapSharedMemory: '0x13',
          svcUnmapSharedMemory: '0x14',
          svcCreateTransferMemory: '0x15',
          svcCloseHandle: '0x16',
          svcResetSignal: '0x17',
          svcWaitSynchronization: '0x18',
          svcCancelSynchronization: '0x19',
          svcArbitrateLock: '0x1A',
          svcArbitrateUnlock: '0x1B',
          svcWaitProcessWideKeyAtomic: '0x1C',
          svcSignalProcessWideKey: '0x1D',
          svcGetSystemTick: '0x1E',
          svcConnectToNamedPort: '0x1F',
          svcSendSyncRequest: '0x21',
          svcSendSyncRequestWithUserBuffer: '0x22',
          svcGetProcessId: '0x24',
          svcGetThreadId: '0x25',
          svcBreak: '0x26',
          svcOutputDebugString: '0x27',
          svcGetInfo: '0x29',
          svcMapPhysicalMemory: '0x2C',
          svcUnmapPhysicalMemory: '0x2D',
          svcGetThreadContext3: '0x32',
          svcWaitForAddress: '0x34',
          svcSignalToAddress: '0x35',
          svcSynchronizePreemptionState: '0x36',
          svcCallSecureMonitor: '0x7F',
        },
      },
      {
        type: 'min_kernel_version',
        value: '0x0030',
      },
      {
        type: 'handle_table_size',
        value: 512,
      },
    ],
  };

  return JSON.stringify(json, null, 2) + '\n';
}

export function buildMainCpp(cfg: ToolchainConfig): string {
  const target = sanitizeTarget(cfg.projectName);

  if (!cfg.includeStateMachine) {
    return `#include <SDL2/SDL.h>
#include <switch.h>

constexpr int SCREEN_W = 1280;
constexpr int SCREEN_H = 720;

int main(int argc, char* argv[]) {
    // Configura entrada padrão do Switch (Joy-Con / Pro Controller / Handheld)
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    // Inicializa vídeo do SDL2 (usa nwindow / EGL / GLESv2 no Switch)
    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow(
        "${target}",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        SCREEN_W,
        SCREEN_H,
        SDL_WINDOW_SHOWN
    );
    if (!window) {
        SDL_Quit();
        return 1;
    }

    SDL_Renderer* renderer = SDL_CreateRenderer(
        window,
        -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC
    );
    if (!renderer) {
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    bool running = true;
    while (appletMainLoop() && running) {
        padUpdate(&pad);
        const u64 kDown = padGetButtonsDown(&pad);

        // Pressione (+) para encerrar o teste
        if (kDown & HidNpadButton_Plus) {
            running = false;
        }

        // Fundo azul escuro simples para validar o pipeline de vídeo
        SDL_SetRenderDrawColor(renderer, 16, 40, 76, 255);
        SDL_RenderClear(renderer);

        // Barra horizontal central branca para confirmar renderização
        SDL_Rect bar{SCREEN_W / 2 - 220, SCREEN_H / 2 - 4, 440, 8};
        SDL_SetRenderDrawColor(renderer, 230, 57, 70, 255);
        SDL_RenderFillRect(renderer, &bar);

        SDL_RenderPresent(renderer);
    }

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
`;
  }

  return `#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>
#include <switch.h>

#include "app_state.hpp"
#include "system_resources.hpp"

constexpr int SCREEN_W = 1280;
constexpr int SCREEN_H = 720;

int main(int argc, char* argv[]) {
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        return 1;
    }
    IMG_Init(IMG_INIT_JPG | IMG_INIT_PNG);
    TTF_Init();

    SDL_Window* window = SDL_CreateWindow(
        "${target}",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        SCREEN_W,
        SCREEN_H,
        SDL_WINDOW_SHOWN
    );
    if (!window) {
        TTF_Quit();
        IMG_Quit();
        SDL_Quit();
        return 1;
    }

    SDL_Renderer* renderer = SDL_CreateRenderer(
        window,
        -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC
    );
    if (!renderer) {
        SDL_DestroyWindow(window);
        TTF_Quit();
        IMG_Quit();
        SDL_Quit();
        return 1;
    }

    AppContext ctx{};
    ctx.renderer = renderer;
    ctx.screenW = SCREEN_W;
    ctx.screenH = SCREEN_H;
    ctx.currentScreen = ScreenId::Intro;
    ctx.running = true;

    // Carrega fonte compartilhada nativa (plGetSharedFontByType) e perfis reais (account.h)
    initNativeResources(ctx);

    while (appletMainLoop() && ctx.running) {
        padUpdate(&pad);
        const u64 kDown = padGetButtonsDown(&pad);

        // Pressione (+) em qualquer tela para sair (útil no modo .nro / teste)
        if (kDown & HidNpadButton_Plus) {
            ctx.running = false;
            break;
        }

        switch (ctx.currentScreen) {
            case ScreenId::Intro:
                updateAndRenderIntro(ctx, kDown);
                break;
            case ScreenId::ProfileSelect:
                updateAndRenderProfileSelect(ctx, kDown);
                break;
            case ScreenId::Home:
                updateAndRenderHome(ctx, kDown);
                break;
            case ScreenId::Exit:
                ctx.running = false;
                break;
        }

        SDL_RenderPresent(renderer);
    }

    destroyNativeResources(ctx);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    TTF_Quit();
    IMG_Quit();
    SDL_Quit();
    return 0;
}
`;
}

export function buildAppStateHpp(): string {
  return `#pragma once

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <switch.h>

#include <string>
#include <vector>

enum class ScreenId {
    Intro,
    ProfileSelect,
    Home,
    Exit
};

struct UserProfileEntry {
    AccountUid uid{};
    std::string nickname;
    SDL_Texture* avatar = nullptr;
};

struct AppContext {
    SDL_Renderer* renderer = nullptr;
    int screenW = 1280;
    int screenH = 720;

    ScreenId currentScreen = ScreenId::Intro;
    bool running = true;

    // Recursos nativos do sistema (sem arquivos externos)
    bool plReady = false;
    bool accountReady = false;
    TTF_Font* fontSmall = nullptr;
    TTF_Font* fontMedium = nullptr;
    TTF_Font* fontLarge = nullptr;

    std::vector<UserProfileEntry> profiles;
    int selectedProfileIndex = 0;

    Uint32 introStartTicks = 0;
};

// Telas separadas em source/
void updateAndRenderIntro(AppContext& ctx, u64 kDown);
void updateAndRenderProfileSelect(AppContext& ctx, u64 kDown);
void updateAndRenderHome(AppContext& ctx, u64 kDown);
`;
}

export function buildSystemResourcesHpp(): string {
  return `#pragma once

#include "app_state.hpp"

void initNativeResources(AppContext& ctx);
void destroyNativeResources(AppContext& ctx);
void drawText(
    SDL_Renderer* renderer,
    TTF_Font* font,
    const std::string& text,
    int x,
    int y,
    SDL_Color color,
    bool centered = false
);
`;
}

export function buildSystemResourcesCpp(): string {
  return `#include "system_resources.hpp"

#include <SDL2/SDL_image.h>
#include <cstring>

static TTF_Font* loadSharedFont(int ptSize) {
    PlFontData fontData{};
    if (R_FAILED(plGetSharedFontByType(&fontData, PlSharedFontType_Standard))) {
        return nullptr;
    }
    // O SDL_RWFromConstMem com freesrc=1 mantém o buffer apenas até fechar a fonte
    SDL_RWops* rw = SDL_RWFromConstMem(fontData.address, static_cast<int>(fontData.size));
    if (!rw) return nullptr;
    return TTF_OpenFontRW(rw, 1, ptSize);
}

static SDL_Texture* loadAccountAvatar(SDL_Renderer* renderer, AccountUid uid) {
    AccountProfile profile{};
    if (R_FAILED(accountGetProfile(&profile, uid))) {
        return nullptr;
    }

    u32 imageSize = 0;
    if (R_FAILED(accountProfileGetImageSize(&profile, &imageSize)) || imageSize == 0) {
        accountProfileClose(&profile);
        return nullptr;
    }

    std::vector<u8> jpegBuffer(imageSize);
    u32 loadedSize = 0;
    Result rc = accountProfileLoadImage(&profile, jpegBuffer.data(), imageSize, &loadedSize);
    accountProfileClose(&profile);

    if (R_FAILED(rc) || loadedSize == 0) {
        return nullptr;
    }

    SDL_RWops* rw = SDL_RWFromConstMem(jpegBuffer.data(), static_cast<int>(loadedSize));
    if (!rw) return nullptr;

    SDL_Surface* surface = IMG_Load_RW(rw, 1);
    if (!surface) return nullptr;

    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_FreeSurface(surface);
    return tex;
}

void initNativeResources(AppContext& ctx) {
    if (R_SUCCEEDED(plInitialize(PlServiceType_User))) {
        ctx.plReady = true;
        ctx.fontSmall = loadSharedFont(22);
        ctx.fontMedium = loadSharedFont(30);
        ctx.fontLarge = loadSharedFont(44);
    }

    // Tenta modo System (qlaunch) e faz fallback para Application (hbmenu .nro)
    if (R_SUCCEEDED(accountInitialize(AccountServiceType_System)) ||
        R_SUCCEEDED(accountInitialize(AccountServiceType_Application))) {
        ctx.accountReady = true;

        AccountUid uids[ACC_USER_LIST_SIZE]{};
        s32 count = 0;
        if (R_SUCCEEDED(accountListAllUsers(uids, ACC_USER_LIST_SIZE, &count))) {
            for (s32 i = 0; i < count; ++i) {
                AccountProfile profile{};
                AccountProfileBase base{};
                AccountUserData userData{};

                if (R_FAILED(accountGetProfile(&profile, uids[i]))) continue;
                Result rc = accountProfileGet(&profile, &userData, &base);
                accountProfileClose(&profile);
                if (R_FAILED(rc)) continue;

                UserProfileEntry entry{};
                entry.uid = uids[i];
                entry.nickname = std::string(base.nickname);
                entry.avatar = loadAccountAvatar(ctx.renderer, uids[i]);
                ctx.profiles.push_back(entry);
            }
        }
    }
}

void destroyNativeResources(AppContext& ctx) {
    for (auto& p : ctx.profiles) {
        if (p.avatar) {
            SDL_DestroyTexture(p.avatar);
            p.avatar = nullptr;
        }
    }
    ctx.profiles.clear();

    if (ctx.fontSmall) { TTF_CloseFont(ctx.fontSmall); ctx.fontSmall = nullptr; }
    if (ctx.fontMedium) { TTF_CloseFont(ctx.fontMedium); ctx.fontMedium = nullptr; }
    if (ctx.fontLarge) { TTF_CloseFont(ctx.fontLarge); ctx.fontLarge = nullptr; }

    if (ctx.accountReady) { accountExit(); ctx.accountReady = false; }
    if (ctx.plReady) { plExit(); ctx.plReady = false; }
}

void drawText(
    SDL_Renderer* renderer,
    TTF_Font* font,
    const std::string& text,
    int x,
    int y,
    SDL_Color color,
    bool centered
) {
    if (!font || text.empty()) return;
    SDL_Surface* surf = TTF_RenderUTF8_Blended(font, text.c_str(), color);
    if (!surf) return;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
    if (tex) {
        SDL_Rect dst{centered ? x - surf->w / 2 : x, y, surf->w, surf->h};
        SDL_RenderCopy(renderer, tex, nullptr, &dst);
        SDL_DestroyTexture(tex);
    }
    SDL_FreeSurface(surf);
}
`;
}

export function buildIntroCpp(cfg: ToolchainConfig): string {
  const target = sanitizeTarget(cfg.projectName);
  return `#include "app_state.hpp"
#include "system_resources.hpp"

void updateAndRenderIntro(AppContext& ctx, u64 kDown) {
    if (ctx.introStartTicks == 0) {
        ctx.introStartTicks = SDL_GetTicks();
    }

    const Uint32 elapsed = SDL_GetTicks() - ctx.introStartTicks;

    // Avança para seleção de perfil após 1.4s ou ao pressionar (A)
    if (elapsed > 1400 || (kDown & HidNpadButton_A)) {
        ctx.currentScreen = ctx.profiles.empty() ? ScreenId::Home : ScreenId::ProfileSelect;
        return;
    }

    SDL_SetRenderDrawColor(ctx.renderer, 12, 14, 18, 255);
    SDL_RenderClear(ctx.renderer);

    SDL_Rect accentBar{ctx.screenW / 2 - 110, ctx.screenH / 2 + 26, 220, 4};
    SDL_SetRenderDrawColor(ctx.renderer, 230, 57, 70, 255);
    SDL_RenderFillRect(ctx.renderer, &accentBar);

    drawText(
        ctx.renderer,
        ctx.fontLarge,
        "${target}",
        ctx.screenW / 2,
        ctx.screenH / 2 - 42,
        SDL_Color{235, 238, 244, 255},
        true
    );

    drawText(
        ctx.renderer,
        ctx.fontSmall,
        "Pressione (A) para continuar ou (+) para sair",
        ctx.screenW / 2,
        ctx.screenH - 64,
        SDL_Color{138, 148, 166, 255},
        true
    );
}
`;
}

export function buildProfileSelectCpp(): string {
  return `#include "app_state.hpp"
#include "system_resources.hpp"

void updateAndRenderProfileSelect(AppContext& ctx, u64 kDown) {
    const int count = static_cast<int>(ctx.profiles.size());
    if (count == 0) {
        ctx.currentScreen = ScreenId::Home;
        return;
    }

    if (kDown & HidNpadButton_AnyRight) {
        ctx.selectedProfileIndex = (ctx.selectedProfileIndex + 1) % count;
    } else if (kDown & HidNpadButton_AnyLeft) {
        ctx.selectedProfileIndex = (ctx.selectedProfileIndex - 1 + count) % count;
    } else if (kDown & HidNpadButton_A) {
        ctx.currentScreen = ScreenId::Home;
        return;
    }

    SDL_SetRenderDrawColor(ctx.renderer, 14, 18, 24, 255);
    SDL_RenderClear(ctx.renderer);

    drawText(
        ctx.renderer,
        ctx.fontLarge,
        "Selecione o perfil",
        ctx.screenW / 2,
        120,
        SDL_Color{235, 238, 244, 255},
        true
    );

    const int cardSize = 180;
    const int gap = 48;
    const int totalW = count * cardSize + (count - 1) * gap;
    const int startX = (ctx.screenW - totalW) / 2;
    const int startY = 260;

    for (int i = 0; i < count; ++i) {
        const int x = startX + i * (cardSize + gap);
        const bool selected = (i == ctx.selectedProfileIndex);

        if (selected) {
            SDL_Rect outline{x - 6, startY - 6, cardSize + 12, cardSize + 12};
            SDL_SetRenderDrawColor(ctx.renderer, 230, 57, 70, 255);
            SDL_RenderFillRect(ctx.renderer, &outline);
        }

        SDL_Rect avatarRect{x, startY, cardSize, cardSize};
        if (ctx.profiles[i].avatar) {
            SDL_RenderCopy(ctx.renderer, ctx.profiles[i].avatar, nullptr, &avatarRect);
        } else {
            SDL_SetRenderDrawColor(ctx.renderer, 36, 44, 58, 255);
            SDL_RenderFillRect(ctx.renderer, &avatarRect);
        }

        drawText(
            ctx.renderer,
            ctx.fontSmall,
            ctx.profiles[i].nickname,
            x + cardSize / 2,
            startY + cardSize + 20,
            selected ? SDL_Color{255, 255, 255, 255} : SDL_Color{156, 165, 180, 255},
            true
        );
    }

    drawText(
        ctx.renderer,
        ctx.fontSmall,
        "(<- / ->) Navegar    (A) Confirmar    (+) Sair",
        ctx.screenW / 2,
        ctx.screenH - 64,
        SDL_Color{138, 148, 166, 255},
        true
    );
}
`;
}

export function buildHomeCpp(cfg: ToolchainConfig): string {
  const target = sanitizeTarget(cfg.projectName);
  return `#include "app_state.hpp"
#include "system_resources.hpp"

void updateAndRenderHome(AppContext& ctx, u64 kDown) {
    if ((kDown & HidNpadButton_B) && !ctx.profiles.empty()) {
        ctx.currentScreen = ScreenId::ProfileSelect;
        return;
    }

    SDL_SetRenderDrawColor(ctx.renderer, 16, 40, 76, 255);
    SDL_RenderClear(ctx.renderer);

    // Barra superior minimalista
    SDL_Rect header{0, 0, ctx.screenW, 88};
    SDL_SetRenderDrawColor(ctx.renderer, 12, 22, 42, 255);
    SDL_RenderFillRect(ctx.renderer, &header);

    drawText(
        ctx.renderer,
        ctx.fontMedium,
        "${target}",
        48,
        26,
        SDL_Color{240, 244, 248, 255},
        false
    );

    if (!ctx.profiles.empty()) {
        const auto& user = ctx.profiles[ctx.selectedProfileIndex];
        SDL_Rect miniAvatar{ctx.screenW - 96, 18, 52, 52};
        if (user.avatar) {
            SDL_RenderCopy(ctx.renderer, user.avatar, nullptr, &miniAvatar);
        }
        drawText(
            ctx.renderer,
            ctx.fontSmall,
            user.nickname,
            ctx.screenW - 220,
            30,
            SDL_Color{210, 220, 234, 255},
            false
        );
    }

    drawText(
        ctx.renderer,
        ctx.fontLarge,
        "Pipeline CI/CD validado com sucesso",
        ctx.screenW / 2,
        ctx.screenH / 2 - 44,
        SDL_Color{255, 255, 255, 255},
        true
    );

    drawText(
        ctx.renderer,
        ctx.fontSmall,
        "Modo .nro e exefs.nsp prontos para receber o launcher completo.",
        ctx.screenW / 2,
        ctx.screenH / 2 + 22,
        SDL_Color{174, 192, 214, 255},
        true
    );

    drawText(
        ctx.renderer,
        ctx.fontSmall,
        "(B) Trocar perfil    (+) Sair",
        ctx.screenW / 2,
        ctx.screenH - 64,
        SDL_Color{174, 192, 214, 255},
        true
    );
}
`;
}

export function buildGitignore(): string {
  return `# Saídas de compilação
build/
dist/
*.elf
*.nro
*.nacp
*.nso
*.npdm
*.nsp
*.map
*.zip
*.d
*.o
`;
}

export function buildReadme(cfg: ToolchainConfig): string {
  const target = sanitizeTarget(cfg.projectName);
  const titleId = sanitizeTitleId(cfg.titleId);
  const branch = cfg.branch.trim() || 'main';

  return `# ${target}

Launcher em C++17 para Nintendo Switch compilado automaticamente no GitHub Actions usando \`devkitpro/devkita64:latest\`, \`libnx\` e \`SDL2\`.

## Arquivos gerados em cada push na branch \`${branch}\`

1. \`${target}.nro\` — Aplicativo homebrew padrão (\`sd:/switch/${target}/${target}.nro\`).
2. \`dist/atmosphere/contents/${titleId}/exefs.nsp\` — Pacote \`qlaunch\` pronto para substituir o Menu HOME no Atmosphère.

## Como baixar os arquivos compilados

### Pela aba Actions / Artifacts
1. Abra o repositório no GitHub e clique na aba **Actions**.
2. Selecione o último workflow **Build ${target} (Nintendo Switch)** com ícone verde.
3. Na seção **Artifacts** (rodapé da página), baixe:
   - \`${target}-nro\`
   - \`${target}-qlaunch-${titleId}\`

### Pela aba Releases
1. Clique em **Releases** na lateral direita do repositório.
2. Baixe diretamente \`${target}.nro\` e \`${target}-qlaunch-${titleId}.zip\`.

## Aviso sobre o modo qlaunch (\`${titleId}\`)
Antes de colocar \`exefs.nsp\` em \`sd:/atmosphere/contents/${titleId}/\`, faça backup do cartão SD. Se precisar reverter em caso de erro de boot, basta remover a pasta \`atmosphere/contents/${titleId}/\` pelo PC ou Hekate.
`;
}

export function generateFiles(cfg: ToolchainConfig): GeneratedFile[] {
  const files: GeneratedFile[] = [
    {
      path: '.github/workflows/build.yml',
      language: 'yaml',
      category: 'ci',
      summary: 'Workflow GitHub Actions com devkitpro/devkita64:latest, Artifacts e Releases.',
      content: buildWorkflowYml(cfg),
    },
    {
      path: 'Makefile',
      language: 'makefile',
      category: 'build',
      summary: 'Build C++17 (-O2) com descoberta recursiva em src/ e source/, gerando .nro e exefs.nsp.',
      content: buildMakefile(cfg),
    },
    {
      path: 'config/qlaunch.json',
      language: 'json',
      category: 'config',
      summary: `Metadados NPDM para Title ID ${sanitizeTitleId(cfg.titleId)} (qlaunch) com serviços e limites seguros.`,
      content: buildQlaunchJson(cfg),
    },
    {
      path: 'src/main.cpp',
      language: 'cpp',
      category: 'source',
      summary: cfg.includeStateMachine
        ? 'Ponto de entrada SDL2 + libnx conectado à Máquina de Estados nativa (source/).'
        : 'Teste mínimo SDL2 + libnx (tela azul escura, sai ao apertar +).',
      content: buildMainCpp(cfg),
    },
  ];

  if (cfg.includeStateMachine) {
    files.push(
      {
        path: 'source/app_state.hpp',
        language: 'cpp',
        category: 'source',
        summary: 'Enum ScreenId, estrutura AppContext e assinaturas das telas.',
        content: buildAppStateHpp(),
      },
      {
        path: 'source/system_resources.hpp',
        language: 'cpp',
        category: 'source',
        summary: 'Interface de carregamento de recursos nativos e renderização de texto.',
        content: buildSystemResourcesHpp(),
      },
      {
        path: 'source/system_resources.cpp',
        language: 'cpp',
        category: 'source',
        summary: 'Fonte compartilhada (plGetSharedFontByType) e avatares reais (account.h).',
        content: buildSystemResourcesCpp(),
      },
      {
        path: 'source/intro.cpp',
        language: 'cpp',
        category: 'source',
        summary: 'Tela de abertura da Máquina de Estados.',
        content: buildIntroCpp(cfg),
      },
      {
        path: 'source/profile_select.cpp',
        language: 'cpp',
        category: 'source',
        summary: 'Seletor de perfis reais com avatares carregados via account.h.',
        content: buildProfileSelectCpp(),
      },
      {
        path: 'source/home.cpp',
        language: 'cpp',
        category: 'source',
        summary: 'Tela principal (HOME) exibindo usuário ativo e validação do pipeline.',
        content: buildHomeCpp(cfg),
      },
    );
  }

  files.push(
    {
      path: '.gitignore',
      language: 'gitignore',
      category: 'docs',
      summary: 'Ignora build/, dist/, binários gerados e pacotes zip.',
      content: buildGitignore(),
    },
    {
      path: 'README.md',
      language: 'markdown',
      category: 'docs',
      summary: 'Instruções de compilação automática, download e instalação no SD.',
      content: buildReadme(cfg),
    },
  );

  return files;
}
