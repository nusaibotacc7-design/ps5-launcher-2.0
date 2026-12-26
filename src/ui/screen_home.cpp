#include "ui/screen_home.hpp"
#include "audio/audio_manager.hpp"
#include "core/config.hpp"
#include "imagens/image_cache.hpp"
#include "imagens/sd_storage.hpp"
#include "sistema/launcher_exec.hpp"
#include "sistema/logger.hpp"
#include "sistema/system_actions.hpp"
#include "sistema/title_scanner.hpp"
#include "ui/animations.hpp"
#include "ui/icons.hpp"
#include "ui/screen_control.hpp"
#include "ui/screen_library.hpp"
#include "ui/screen_settings.hpp"
#include "ui/text_renderer.hpp"
#include "ui/theme.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace sl {

namespace {

float g_heroParallaxX = 0.0f;
float g_heroZoom = 1.04f;
int g_prevSelectedIdx = 0;
float g_playPulse = 0.0f;

std::vector<const GameEntry*> buildActiveList(const AppContext& ctx) {
    std::vector<const GameEntry*> out;

    if (ctx.activeTab == HomeTab::Jogos) {
        if (ctx.activeFilter == HomeFilter::Recentes) {
            for (const auto& recKey : ctx.config.recents) {
                for (const auto& t : ctx.titles) {
                    if (makeEntryKey(t.titleId, t.path) == recKey) {
                        out.push_back(&t);
                        break;
                    }
                }
                for (const auto& h : ctx.homebrews) {
                    if (makeEntryKey(h.titleId, h.path) == recKey) {
                        out.push_back(&h);
                        break;
                    }
                }
            }
            if (!out.empty()) return out;
        }
        for (const auto& t : ctx.titles) out.push_back(&t);
    } else {
        for (const auto& h : ctx.homebrews) out.push_back(&h);
    }
    return out;
}

const char* kOptionsLabels[6] = {
    "Trocar Capa, Logo e Fundo",
    "Biblioteca completa e busca",
    "Ajustes e modo HOME",
    "Temas e audio",
    "Diagnostico de memoria",
    "Atualizar lista de jogos"
};

void drawPlatformTag(
    SDL_Renderer* renderer,
    TTF_Font* font,
    const char* label,
    int x,
    int y,
    int* outNextX = nullptr
) {
    int tw = 0;
    TTF_SizeUTF8(font, label, &tw, nullptr);
    const int pw = tw + 14;
    const int ph = 22;
    SDL_Rect tag{x, y, pw, ph};
    drawRoundedRectFilled(renderer, tag, 5, SDL_Color{255, 255, 255, 232});
    drawText(renderer, font, label, x + pw / 2, y + 1, SDL_Color{12, 16, 26, 255}, true);
    if (outNextX) *outNextX = x + pw + 8;
}

} // namespace

void updateAndRenderHome(AppContext& ctx, u64 kDown) {
    const ThemePalette& theme = getTheme(ctx.config.themeIndex);
    const float phaseSec = static_cast<float>(SDL_GetTicks()) * 0.001f;

    std::vector<const GameEntry*> list = buildActiveList(ctx);
    const int gameCount = static_cast<int>(list.size());
    const bool hasLibraryTile = (ctx.activeTab == HomeTab::Jogos);
    const int totalSlots = gameCount + (hasLibraryTile ? 1 : 0);

    if (totalSlots > 0) {
        ctx.selectedItemIndex = std::clamp(ctx.selectedItemIndex, 0, totalSlots - 1);
    } else {
        ctx.selectedItemIndex = 0;
    }

    const bool onLibraryTile = hasLibraryTile && (ctx.selectedItemIndex == gameCount);

    // Tratamento de input do menu de opções ("...")
    if (ctx.optionsMenuOpen) {
        constexpr int kOptCount = 6;
        if (kDown & HidNpadButton_B) {
            ctx.optionsMenuOpen = false;
            if (ctx.audio) ctx.audio->playSfx(SfxId::Back);
        } else if (kDown & HidNpadButton_AnyDown) {
            ctx.optionsMenuIndex = (ctx.optionsMenuIndex + 1) % kOptCount;
            if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
        } else if (kDown & HidNpadButton_AnyUp) {
            ctx.optionsMenuIndex = (ctx.optionsMenuIndex - 1 + kOptCount) % kOptCount;
            if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
        } else if (kDown & HidNpadButton_A) {
            ctx.optionsMenuOpen = false;
            if (ctx.audio) ctx.audio->playSfx(SfxId::Confirm);
            switch (ctx.optionsMenuIndex) {
                case 0:
                    if (!onLibraryTile && gameCount > 0) {
                        ctx.artworkTarget = *list[ctx.selectedItemIndex];
                        ctx.returnScreen = ScreenId::Home;
                        ctx.currentScreen = ScreenId::Artwork;
                        return;
                    }
                    break;
                case 1:
                    resetLibraryState();
                    ctx.currentScreen = ScreenId::Library;
                    return;
                case 2:
                    resetSettingsState(ctx);
                    ctx.returnScreen = ScreenId::Home;
                    ctx.currentScreen = ScreenId::Settings;
                    return;
                case 3:
                    ctx.returnScreen = ScreenId::Home;
                    ctx.currentScreen = ScreenId::AudioTheme;
                    return;
                case 4:
                    ctx.returnScreen = ScreenId::Home;
                    ctx.currentScreen = ScreenId::Diagnostics;
                    return;
                case 5:
                    if (ctx.imageCache) ctx.imageCache->clear();
                    scanAllEntries(ctx);
                    showToast(ctx, ctx.scanStatusMessage);
                    break;
            }
        }
    } else {
        if (kDown & HidNpadButton_L) {
            if (ctx.activeTab != HomeTab::Jogos) {
                ctx.activeTab = HomeTab::Jogos;
                ctx.activeFilter = HomeFilter::Todos;
                ctx.selectedItemIndex = 0;
                ctx.carouselFocusX = 0.0f;
                g_prevSelectedIdx = 0;
                if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
            }
        } else if (kDown & HidNpadButton_R) {
            if (ctx.activeTab != HomeTab::Midia) {
                ctx.activeTab = HomeTab::Midia;
                ctx.activeFilter = HomeFilter::Homebrews;
                ctx.selectedItemIndex = 0;
                ctx.carouselFocusX = 0.0f;
                g_prevSelectedIdx = 0;
                if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
            }
        } else if ((kDown & HidNpadButton_ZL) && ctx.activeTab == HomeTab::Jogos) {
            ctx.activeFilter = (ctx.activeFilter == HomeFilter::Recentes) ? HomeFilter::Todos : HomeFilter::Recentes;
            ctx.selectedItemIndex = 0;
            ctx.carouselFocusX = 0.0f;
            g_prevSelectedIdx = 0;
            if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
        } else if (kDown & HidNpadButton_ZR) {
            resetLibraryState();
            if (ctx.audio) ctx.audio->playSfx(SfxId::OpenMenu);
            ctx.currentScreen = ScreenId::Library;
            return;
        } else if (kDown & HidNpadButton_Plus) {
            resetControlCenterState();
            ctx.returnScreen = ScreenId::Home;
            if (ctx.audio) ctx.audio->playSfx(SfxId::OpenMenu);
            ctx.currentScreen = ScreenId::ControlCenter;
            return;
        } else if (kDown & HidNpadButton_Minus) {
            ctx.returnScreen = ScreenId::Home;
            if (ctx.audio) ctx.audio->playSfx(SfxId::OpenMenu);
            ctx.currentScreen = ScreenId::AudioTheme;
            return;
        } else if (kDown & HidNpadButton_Y) {
            ctx.returnScreen = ScreenId::Home;
            if (ctx.audio) ctx.audio->playSfx(SfxId::OpenMenu);
            ctx.currentScreen = ScreenId::Diagnostics;
            return;
        } else if (kDown & HidNpadButton_X) {
            ctx.optionsMenuOpen = true;
            ctx.optionsMenuIndex = 0;
            if (ctx.audio) ctx.audio->playSfx(SfxId::OpenMenu);
        } else if ((kDown & HidNpadButton_B) && !ctx.profiles.empty()) {
            if (ctx.audio) ctx.audio->playSfx(SfxId::Back);
            ctx.currentScreen = ScreenId::ProfileSelect;
            return;
        } else if (totalSlots > 0) {
            if (kDown & HidNpadButton_AnyRight) {
                ctx.selectedItemIndex = (ctx.selectedItemIndex + 1) % totalSlots;
                if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
            } else if (kDown & HidNpadButton_AnyLeft) {
                ctx.selectedItemIndex = (ctx.selectedItemIndex - 1 + totalSlots) % totalSlots;
                if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
            } else if (kDown & HidNpadButton_A) {
                if (hasLibraryTile && ctx.selectedItemIndex == gameCount) {
                    resetLibraryState();
                    if (ctx.audio) ctx.audio->playSfx(SfxId::Confirm);
                    ctx.currentScreen = ScreenId::Library;
                    return;
                }
                if (gameCount > 0 && ctx.selectedItemIndex < gameCount) {
                    const GameEntry chosen = *list[ctx.selectedItemIndex];
                    pushRecentKey(ctx.config, makeEntryKey(chosen.titleId, chosen.path));
                    std::string err;
                    if (ctx.sdmcMounted) saveConfig(ctx.baseDir, ctx.config, err);
                    if (ctx.audio) ctx.audio->playSfx(SfxId::Confirm);
                    std::string launchErr;
                    if (!launchEntry(ctx, chosen, launchErr)) {
                        showToast(ctx, launchErr, 3600);
                    } else if (!ctx.running) {
                        return;
                    }
                }
            }
        }
    }

    // Recalcula lista ativa após possíveis mudanças de aba/filtro
    list = buildActiveList(ctx);
    const int activeGames = static_cast<int>(list.size());
    const bool showLibTile = (ctx.activeTab == HomeTab::Jogos);
    const int activeSlots = activeGames + (showLibTile ? 1 : 0);
    if (activeSlots > 0) {
        ctx.selectedItemIndex = std::clamp(ctx.selectedItemIndex, 0, activeSlots - 1);
    } else {
        ctx.selectedItemIndex = 0;
    }
    const bool isLibSelected = showLibTile && (ctx.selectedItemIndex == activeGames);
    const GameEntry* selected = (!isLibSelected && activeGames > 0) ? list[ctx.selectedItemIndex] : nullptr;

    // Animações fluidas de carrossel e parallax suave do fundo Hero
    ctx.carouselFocusX = smoothApproach(ctx.carouselFocusX, static_cast<float>(ctx.selectedItemIndex), 0.16f, ctx.frameDt);
    const std::string curHeroKey = selected ? makeEntryKey(selected->titleId, selected->path) : "__library__";
    if (curHeroKey != ctx.lastHeroKey) {
        const int deltaDir = (ctx.selectedItemIndex >= g_prevSelectedIdx) ? 1 : -1;
        g_prevSelectedIdx = ctx.selectedItemIndex;
        ctx.lastHeroKey = curHeroKey;
        ctx.heroFadeAlpha = 0.0f;
        g_heroParallaxX = static_cast<float>(deltaDir * 36);
        g_heroZoom = 1.07f;
        g_playPulse = 1.0f;
    }
    ctx.heroFadeAlpha = smoothApproach(ctx.heroFadeAlpha, 1.0f, 0.24f, ctx.frameDt);
    g_heroParallaxX = smoothApproach(g_heroParallaxX, 0.0f, 0.30f, ctx.frameDt);
    g_heroZoom = smoothApproach(g_heroZoom, 1.02f, 0.34f, ctx.frameDt);
    g_playPulse = smoothApproach(g_playPulse, 0.0f, 0.22f, ctx.frameDt);

    // Pré-carrega janela visível no cache LRU
    if (ctx.imageCache && activeGames > 0) {
        const int maxVisible = ctx.docked ? 10 : 8;
        const int focusGame = std::clamp(ctx.selectedItemIndex, 0, activeGames - 1);
        const int winStart = std::max(0, focusGame - 2);
        const int winEnd = std::min(activeGames - 1, focusGame + maxVisible);
        std::vector<GameEntry> window;
        window.reserve(static_cast<size_t>(winEnd - winStart + 1));
        for (int i = winStart; i <= winEnd; ++i) {
            window.push_back(*list[i]);
        }
        ctx.imageCache->prefetchWindow(
            window,
            focusGame - winStart,
            0,
            static_cast<int>(window.size())
        );
        ctx.imageCache->pumpUploads(ctx.renderer, 2);
    }

    // 1) Fundo dinâmico em tela cheia: degradê safira + onda luminosa + Hero com parallax e scrim
    drawVerticalGradient(ctx.renderer, 0, 0, ctx.logicalW, ctx.logicalH, theme.bgTop, theme.bgBottom);
    drawAmbientWaveRibbon(ctx.renderer, ctx.logicalW, ctx.logicalH, phaseSec, theme.accent);

    if (selected && ctx.imageCache) {
        SDL_Texture* heroTex = ctx.imageCache->getOrRequest(ImageKind::Hero, *selected);
        if (heroTex) {
            SDL_SetTextureBlendMode(heroTex, SDL_BLENDMODE_BLEND);
            SDL_SetTextureAlphaMod(heroTex, static_cast<Uint8>(std::clamp(ctx.heroFadeAlpha, 0.0f, 1.0f) * 255.0f));
            const int dw = static_cast<int>(ctx.logicalW * g_heroZoom);
            const int dh = static_cast<int>(ctx.logicalH * g_heroZoom);
            SDL_Rect full{
                (ctx.logicalW - dw) / 2 + static_cast<int>(g_heroParallaxX),
                (ctx.logicalH - dh) / 2,
                dw,
                dh
            };
            SDL_RenderCopy(ctx.renderer, heroTex, nullptr, &full);
            SDL_SetTextureAlphaMod(heroTex, 255);
        }
    }
    drawHeroScrim(ctx.renderer, ctx.logicalW, ctx.logicalH, theme);

    const int marginX = ctx.docked ? 84 : 52;
    const int topY = ctx.docked ? 38 : 26;

    // 2) Barra superior limpa: abas Jogos / Mídia à esquerda
    const std::string jogosLabel = (ctx.activeFilter == HomeFilter::Recentes && ctx.activeTab == HomeTab::Jogos)
        ? "Jogos  ·  Recentes"
        : "Jogos";
    drawText(
        ctx.renderer,
        ctx.fontMedium,
        jogosLabel,
        marginX,
        topY,
        ctx.activeTab == HomeTab::Jogos ? SDL_Color{255, 255, 255, 255} : theme.textMuted
    );
    int jogosW = 0;
    TTF_SizeUTF8(ctx.fontMedium, jogosLabel.c_str(), &jogosW, nullptr);
    drawText(
        ctx.renderer,
        ctx.fontMedium,
        "Midia",
        marginX + jogosW + (ctx.docked ? 48 : 34),
        topY,
        ctx.activeTab == HomeTab::Midia ? SDL_Color{255, 255, 255, 255} : theme.textMuted
    );

    // Ícones utilitários + avatar circular + relógio ao vivo no topo direito
    std::string timeStr;
    std::string dateStr;
    formatClockDateTime(ctx, timeStr, dateStr);
    int timeW = 0;
    TTF_SizeUTF8(ctx.fontMedium, timeStr.c_str(), &timeW, nullptr);

    int rx = ctx.logicalW - marginX;
    rx -= timeW;
    drawText(ctx.renderer, ctx.fontMedium, timeStr, rx, topY, theme.textPrimary);
    rx -= (ctx.docked ? 32 : 24);

    if (!ctx.profiles.empty()) {
        const auto& user = ctx.profiles[ctx.selectedProfileIndex];
        const int avSize = ctx.docked ? 42 : 34;
        rx -= avSize;
        SDL_Rect avRect{rx, topY - 2, avSize, avSize};
        if (user.avatar) {
            SDL_RenderCopy(ctx.renderer, user.avatar, nullptr, &avRect);
        } else {
            drawCircleFilled(ctx.renderer, rx + avSize / 2, avRect.y + avSize / 2, avSize / 2, theme.surfaceActive);
        }
        drawCircleOutline(ctx.renderer, rx + avSize / 2, avRect.y + avSize / 2, avSize / 2, 2, SDL_Color{255, 255, 255, 190});
        rx -= (ctx.docked ? 38 : 30);
    }

    drawUiIcon(ctx.renderer, UiIcon::Settings, rx, topY + 15, 24, theme.textMuted);
    rx -= (ctx.docked ? 50 : 40);
    drawUiIcon(ctx.renderer, UiIcon::Memory, rx, topY + 15, 24, theme.textMuted);
    rx -= (ctx.docked ? 50 : 40);
    drawUiIcon(ctx.renderer, UiIcon::Search, rx, topY + 15, 24, theme.textMuted);

    // 3) Carrossel horizontal no topo com foco expandido e anel branco luminoso
    const int baseSize = ctx.docked ? 116 : 86;
    const int selSize = ctx.docked ? 158 : 118;
    const int slotGap = ctx.docked ? 18 : 14;
    const int carouselY = ctx.docked ? 122 : 90;
    const int maxVisible = ctx.docked ? 10 : 8;

    const float startScroll = std::max(0.0f, ctx.carouselFocusX - 0.35f);
    int drawX = marginX - static_cast<int>((startScroll - std::floor(startScroll)) * (baseSize + slotGap));
    const int firstIdx = static_cast<int>(std::floor(startScroll));
    const int lastIdx = std::min(activeSlots - 1, firstIdx + maxVisible + 1);

    SDL_Rect focusedRect{marginX, carouselY, selSize, selSize};

    for (int i = firstIdx; i <= lastIdx; ++i) {
        const bool isSel = (i == ctx.selectedItemIndex);
        const bool isLibCard = showLibTile && (i == activeGames);
        const float dist = std::fabs(static_cast<float>(i) - ctx.carouselFocusX);
        const float expand = std::clamp(1.0f - dist, 0.0f, 1.0f);
        const int size = baseSize + static_cast<int>((selSize - baseSize) * expand);

        SDL_Rect card{drawX, carouselY, size, size};
        if (isSel) {
            focusedRect = card;
            drawWhiteFocusRing(ctx.renderer, card, 18, theme.accentGlow);
        }

        if (isLibCard) {
            drawRoundedRectFilled(ctx.renderer, card, 16, SDL_Color{24, 34, 58, 224});
            drawUiIcon(
                ctx.renderer,
                UiIcon::Library,
                card.x + card.w / 2,
                card.y + card.h / 2,
                size / 2,
                isSel ? SDL_Color{255, 255, 255, 255} : theme.textPrimary
            );
        } else {
            drawRoundedRectFilled(ctx.renderer, card, 16, theme.surface);
            SDL_Texture* tex = ctx.imageCache
                ? ctx.imageCache->getOrRequest(ImageKind::Icon, *list[i])
                : nullptr;
            if (tex) {
                SDL_Rect inner{card.x + 2, card.y + 2, card.w - 4, card.h - 4};
                SDL_RenderCopy(ctx.renderer, tex, nullptr, &inner);
            } else {
                drawUiIcon(ctx.renderer, UiIcon::Artwork, card.x + card.w / 2, card.y + card.h / 2, size / 3, theme.textMuted);
            }
        }

        if (!isSel) {
            drawRoundedRectOutline(ctx.renderer, card, 16, 1, SDL_Color{255, 255, 255, 42});
        }

        drawX += size + slotGap;
        if (drawX > ctx.logicalW) break;
    }

    // Título curto + etiqueta Switch/.NRO alinhado logo abaixo do ícone focado (como no vídeo)
    if (isLibSelected) {
        drawText(
            ctx.renderer,
            ctx.fontSmall,
            "Biblioteca de Jogos",
            focusedRect.x + focusedRect.w + 18,
            focusedRect.y + focusedRect.h - 28,
            theme.textPrimary
        );

        // Prévia elegante da Biblioteca de Jogos abaixo do carrossel
        const int secY = carouselY + selSize + (ctx.docked ? 62 : 42);
        drawText(ctx.renderer, ctx.fontLarge, "Biblioteca de Jogos", marginX, secY, theme.textPrimary);

        char countBuf[96]{};
        std::snprintf(
            countBuf,
            sizeof(countBuf),
            "Todos: %zu  ·  Jogos: %zu  ·  Homebrews: %zu",
            ctx.titles.size() + ctx.homebrews.size(),
            ctx.titles.size(),
            ctx.homebrews.size()
        );
        drawText(ctx.renderer, ctx.fontSmall, countBuf, marginX, secY + (ctx.docked ? 56 : 44), theme.textMuted);

        const int previewCols = ctx.docked ? 6 : 5;
        const int pGap = ctx.docked ? 22 : 18;
        const int pSize = ctx.docked ? 176 : 138;
        const int pY = secY + (ctx.docked ? 104 : 84);
        const int previewCount = std::min(activeGames, previewCols);
        for (int i = 0; i < previewCount; ++i) {
            SDL_Rect pr{marginX + i * (pSize + pGap), pY, pSize, pSize};
            drawGlassCard(ctx.renderer, pr, 16, false, theme);
            SDL_Texture* tex = ctx.imageCache
                ? ctx.imageCache->getOrRequest(ImageKind::Icon, *list[i])
                : nullptr;
            if (tex) {
                SDL_Rect inner{pr.x + 2, pr.y + 2, pr.w - 4, pr.h - 4};
                SDL_RenderCopy(ctx.renderer, tex, nullptr, &inner);
            } else {
                drawUiIcon(ctx.renderer, UiIcon::Artwork, pr.x + pr.w / 2, pr.y + pr.h / 2, pSize / 3, theme.textMuted);
            }
        }
        if (activeGames == 0) {
            drawText(ctx.renderer, ctx.fontMedium, "Nenhum jogo instalado encontrado.", marginX, pY + 40, theme.textMuted);
        }

        const int btnY = ctx.logicalH - (ctx.docked ? 148 : 118);
        SDL_Rect openBtn{marginX, btnY, ctx.docked ? 250 : 210, ctx.docked ? 58 : 48};
        drawRoundedRectFilled(ctx.renderer, openBtn, openBtn.h / 2, SDL_Color{255, 255, 255, 248});
        drawText(ctx.renderer, ctx.fontMedium, "Abrir colecao", openBtn.x + openBtn.w / 2, openBtn.y + (openBtn.h - 28) / 2, SDL_Color{12, 16, 26, 255}, true);
    } else if (selected) {
        // Nome + selo inline logo à direita do tile focado (espelhando o layout dos vídeos)
        const int inlineX = focusedRect.x + focusedRect.w + 18;
        const int inlineY = focusedRect.y + focusedRect.h - 28;
        int nameW = 0;
        const int maxInlineW = ctx.logicalW - inlineX - marginX - 96;
        TTF_SizeUTF8(ctx.fontSmall, selected->name.c_str(), &nameW, nullptr);
        nameW = std::min(nameW, std::max(80, maxInlineW));
        drawText(ctx.renderer, ctx.fontSmall, selected->name, inlineX, inlineY, theme.textPrimary, false, maxInlineW);
        drawPlatformTag(
            ctx.renderer,
            ctx.fontSmall,
            selected->kind == EntryKind::Homebrew ? "NRO" : "Switch",
            inlineX + nameW + 10,
            inlineY + 1
        );

        // Logo ou título principal grande na área inferior esquerda
        const int heroInfoY = ctx.docked ? 430 : 292;
        SDL_Texture* logoTex = ctx.imageCache
            ? ctx.imageCache->getOrRequest(ImageKind::Logo, *selected)
            : nullptr;

        if (logoTex) {
            const int lw = ctx.docked ? 520 : 380;
            const int lh = ctx.docked ? 195 : 142;
            SDL_Rect lRect{marginX, heroInfoY - 12, lw, lh};
            SDL_SetTextureAlphaMod(logoTex, static_cast<Uint8>(std::clamp(ctx.heroFadeAlpha, 0.0f, 1.0f) * 255.0f));
            SDL_RenderCopy(ctx.renderer, logoTex, nullptr, &lRect);
            SDL_SetTextureAlphaMod(logoTex, 255);
        } else {
            drawText(
                ctx.renderer,
                ctx.fontLarge,
                selected->name,
                marginX,
                heroInfoY + 24,
                SDL_Color{255, 255, 255, 255},
                false,
                ctx.logicalW - marginX * 2 - 80
            );
            if (!selected->author.empty()) {
                drawText(ctx.renderer, ctx.fontSmall, selected->author, marginX, heroInfoY + 76, theme.textMuted, false, 600);
            }
        }

        // Botão pílula branco puro "Jogar" + botão circular "..." de vidro fosco
        const int btnY = ctx.docked ? 660 : 478;
        const int pulseGrow = static_cast<int>(g_playPulse * 4.0f);
        SDL_Rect playBtn{
            marginX - pulseGrow / 2,
            btnY - pulseGrow / 2,
            (ctx.docked ? 248 : 204) + pulseGrow,
            (ctx.docked ? 60 : 52) + pulseGrow
        };
        drawAmbientGlowRect(ctx.renderer, playBtn, playBtn.h / 2, SDL_Color{255, 255, 255, 65});
        drawRoundedRectFilled(ctx.renderer, playBtn, playBtn.h / 2, SDL_Color{255, 255, 255, 248});
        drawText(
            ctx.renderer,
            ctx.fontMedium,
            "Jogar",
            playBtn.x + playBtn.w / 2,
            playBtn.y + (playBtn.h - 28) / 2,
            SDL_Color{12, 16, 26, 255},
            true
        );

        const int moreR = playBtn.h / 2;
        const int moreCx = playBtn.x + playBtn.w + 20 + moreR;
        const int moreCy = playBtn.y + moreR;
        drawCircleFilled(ctx.renderer, moreCx, moreCy, moreR, SDL_Color{34, 40, 56, 212});
        drawCircleOutline(ctx.renderer, moreCx, moreCy, moreR, 1, SDL_Color{255, 255, 255, 110});
        drawText(ctx.renderer, ctx.fontMedium, "...", moreCx, moreCy - 18, SDL_Color{255, 255, 255, 255}, true);
    } else {
        drawText(
            ctx.renderer,
            ctx.fontMedium,
            ctx.activeTab == HomeTab::Jogos
                ? "Nenhum jogo instalado encontrado."
                : "Nenhum homebrew (.nro) encontrado em sdmc:/switch/.",
            marginX,
            ctx.logicalH / 2 - 20,
            theme.textMuted
        );
    }

    // 5) Toast temporário em vidro fosco
    if (!ctx.toastMessage.empty() && SDL_GetTicks() < ctx.toastExpireTicks) {
        SDL_Rect toast{marginX, ctx.logicalH - 116, ctx.docked ? 640 : 540, 42};
        drawRoundedRectFilled(ctx.renderer, toast, 12, SDL_Color{18, 22, 34, 232});
        drawRoundedRectOutline(ctx.renderer, toast, 12, 1, SDL_Color{255, 255, 255, 130});
        drawText(ctx.renderer, ctx.fontSmall, ctx.toastMessage, toast.x + 18, toast.y + 10, theme.textPrimary, false, toast.w - 36);
    }

    // 6) Rodapé exclusivo com botões oficiais do Nintendo Switch
    const int hy = ctx.logicalH - 46;
    int nextX = marginX;
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "A", isLibSelected ? "Abrir" : "Jogar", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "X", "Opcoes", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "L/R", "Abas", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "ZR", "Biblioteca", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "Y", "RAM", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "-", "Temas", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "+", "Controle", nextX, hy, theme.textMuted, &nextX);

    // 7) Drawer do menu de opções ("...") em vidro fosco
    if (ctx.optionsMenuOpen) {
        SDL_SetRenderDrawBlendMode(ctx.renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(ctx.renderer, 4, 6, 12, 165);
        SDL_Rect dim{0, 0, ctx.logicalW, ctx.logicalH};
        SDL_RenderFillRect(ctx.renderer, &dim);

        const int mw = ctx.docked ? 520 : 440;
        const int mh = 424;
        const int mx = (ctx.logicalW - mw) / 2;
        const int my = (ctx.logicalH - mh) / 2;
        SDL_Rect modal{mx, my, mw, mh};
        drawRoundedRectFilled(ctx.renderer, modal, 22, SDL_Color{18, 23, 36, 240});
        drawRoundedRectOutline(ctx.renderer, modal, 22, 1, SDL_Color{255, 255, 255, 72});
        drawText(ctx.renderer, ctx.fontMedium, "Opcoes", mx + 28, my + 22, theme.textPrimary);

        for (int i = 0; i < 6; ++i) {
            const bool sel = (i == ctx.optionsMenuIndex);
            SDL_Rect item{mx + 20, my + 72 + i * 54, mw - 40, 46};
            drawGlassCard(ctx.renderer, item, 12, sel, theme);
            drawText(ctx.renderer, ctx.fontSmall, kOptionsLabels[i], item.x + 18, item.y + 12, sel ? SDL_Color{255, 255, 255, 255} : theme.textMuted);
        }
    }
}

} // namespace sl
