#include "ui/screen_home.hpp"
#include "audio/audio_manager.hpp"
#include "core/config.hpp"
#include "imagens/image_cache.hpp"
#include "imagens/sd_storage.hpp"
#include "sistema/launcher_exec.hpp"
#include "sistema/logger.hpp"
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

namespace sl {

namespace {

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

} // namespace

void updateAndRenderHome(AppContext& ctx, u64 kDown) {
    const ThemePalette& theme = getTheme(ctx.config.themeIndex);
    std::vector<const GameEntry*> list = buildActiveList(ctx);
    const int total = static_cast<int>(list.size());

    if (total > 0) {
        ctx.selectedItemIndex = std::clamp(ctx.selectedItemIndex, 0, total - 1);
    } else {
        ctx.selectedItemIndex = 0;
    }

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
                    if (total > 0) {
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
        // Navegação principal da Home
        if (kDown & HidNpadButton_L) {
            if (ctx.activeTab != HomeTab::Jogos) {
                ctx.activeTab = HomeTab::Jogos;
                ctx.activeFilter = HomeFilter::Todos;
                ctx.selectedItemIndex = 0;
                ctx.carouselFocusX = 0.0f;
                if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
            }
        } else if (kDown & HidNpadButton_R) {
            if (ctx.activeTab != HomeTab::Midia) {
                ctx.activeTab = HomeTab::Midia;
                ctx.activeFilter = HomeFilter::Homebrews;
                ctx.selectedItemIndex = 0;
                ctx.carouselFocusX = 0.0f;
                if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
            }
        } else if ((kDown & HidNpadButton_ZL) && ctx.activeTab == HomeTab::Jogos) {
            ctx.activeFilter = (ctx.activeFilter == HomeFilter::Recentes) ? HomeFilter::Todos : HomeFilter::Recentes;
            ctx.selectedItemIndex = 0;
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
        } else if (total > 0) {
            if (kDown & HidNpadButton_AnyRight) {
                ctx.selectedItemIndex = (ctx.selectedItemIndex + 1) % total;
                if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
            } else if (kDown & HidNpadButton_AnyLeft) {
                ctx.selectedItemIndex = (ctx.selectedItemIndex - 1 + total) % total;
                if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
            } else if (kDown & HidNpadButton_A) {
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

    // Atualiza lista após eventual troca de aba
    list = buildActiveList(ctx);
    const int activeTotal = static_cast<int>(list.size());
    const int maxCarouselVisible = ctx.docked ? 9 : 7;

    if (activeTotal > 0) {
        ctx.selectedItemIndex = std::clamp(ctx.selectedItemIndex, 0, activeTotal - 1);
        ctx.carouselFocusX = smoothApproach(ctx.carouselFocusX, static_cast<float>(ctx.selectedItemIndex), 0.19f, ctx.frameDt);

        // Pré-carrega apenas janela visível + Hero/Logo do item atual e vizinhos imediatos
        if (ctx.imageCache) {
            const int winStart = std::max(0, ctx.selectedItemIndex - 3);
            const int winEnd = std::min(activeTotal - 1, ctx.selectedItemIndex + maxCarouselVisible);
            std::vector<GameEntry> window;
            window.reserve(static_cast<size_t>(winEnd - winStart + 1));
            for (int i = winStart; i <= winEnd; ++i) {
                window.push_back(*list[i]);
            }
            ctx.imageCache->prefetchWindow(
                window,
                ctx.selectedItemIndex - winStart,
                0,
                static_cast<int>(window.size())
            );
            ctx.imageCache->pumpUploads(ctx.renderer, 2);
        }
    }

    // Crossfade suave do fundo dinâmico (Hero)
    const GameEntry* selected = (activeTotal > 0) ? list[ctx.selectedItemIndex] : nullptr;
    const std::string curHeroKey = selected ? makeEntryKey(selected->titleId, selected->path) : "";
    if (curHeroKey != ctx.lastHeroKey) {
        ctx.lastHeroKey = curHeroKey;
        ctx.heroFadeAlpha = 0.0f;
    }
    ctx.heroFadeAlpha = smoothApproach(ctx.heroFadeAlpha, 1.0f, 0.24f, ctx.frameDt);

    // 1) Fundo dinâmico em tela cheia + degradê escuro
    drawVerticalGradient(ctx.renderer, 0, 0, ctx.logicalW, ctx.logicalH, theme.bgTop, theme.bgBottom);
    if (selected && ctx.imageCache) {
        SDL_Texture* heroTex = ctx.imageCache->getOrRequest(ImageKind::Hero, *selected);
        if (heroTex) {
            SDL_SetTextureBlendMode(heroTex, SDL_BLENDMODE_BLEND);
            SDL_SetTextureAlphaMod(heroTex, static_cast<Uint8>(ctx.heroFadeAlpha * 255.0f));
            SDL_Rect full{0, 0, ctx.logicalW, ctx.logicalH};
            SDL_RenderCopy(ctx.renderer, heroTex, nullptr, &full);
            SDL_SetTextureAlphaMod(heroTex, 255);
        }
    }
    drawHeroScrim(ctx.renderer, ctx.logicalW, ctx.logicalH, theme);

    const int marginX = ctx.docked ? 84 : 56;
    const int topY = ctx.docked ? 42 : 30;

    // 2) Abas principais no topo esquerdo (Jogos | Mídia)
    drawText(
        ctx.renderer,
        ctx.fontMedium,
        ctx.activeFilter == HomeFilter::Recentes && ctx.activeTab == HomeTab::Jogos ? "Jogos  ·  Recentes" : "Jogos",
        marginX,
        topY,
        ctx.activeTab == HomeTab::Jogos ? theme.textPrimary : theme.textMuted
    );
    drawText(
        ctx.renderer,
        ctx.fontMedium,
        "Midia",
        marginX + (ctx.docked ? 270 : 210),
        topY,
        ctx.activeTab == HomeTab::Midia ? theme.textPrimary : theme.textMuted
    );

    // Sublinhado sutil da aba ativa
    SDL_Rect tabLine{
        ctx.activeTab == HomeTab::Jogos ? marginX : marginX + (ctx.docked ? 270 : 210),
        topY + 38,
        66,
        3
    };
    drawRoundedRectFilled(ctx.renderer, tabLine, 2, theme.accent);

    // Ícones minimalistas no topo direito (Biblioteca, Áudio/Tema, Diagnóstico, Perfil)
    int iconX = ctx.logicalW - marginX;
    if (!ctx.profiles.empty()) {
        const auto& user = ctx.profiles[ctx.selectedProfileIndex];
        const int avSize = ctx.docked ? 48 : 40;
        iconX -= avSize;
        SDL_Rect avRect{iconX, topY - 4, avSize, avSize};
        if (user.avatar) {
            SDL_RenderCopy(ctx.renderer, user.avatar, nullptr, &avRect);
        } else {
            drawRoundedRectFilled(ctx.renderer, avRect, avSize / 2, theme.surfaceActive);
        }
        drawRoundedRectOutline(ctx.renderer, avRect, avSize / 2, 2, theme.border);
        iconX -= 36;
    }

    drawUiIcon(ctx.renderer, UiIcon::Memory, iconX, topY + 16, 26, theme.textMuted);
    iconX -= 48;
    drawUiIcon(ctx.renderer, UiIcon::Audio, iconX, topY + 16, 26, theme.textMuted);
    iconX -= 48;
    drawUiIcon(ctx.renderer, UiIcon::Search, iconX, topY + 16, 26, theme.textMuted);

    // 3) Carrossel horizontal no topo com ícones arredondados e expansão suave do selecionado
    const int baseSize = ctx.docked ? 122 : 92;
    const int selSize = ctx.docked ? 168 : 126;
    const int slotGap = ctx.docked ? 22 : 16;
    const int carouselY = ctx.docked ? 126 : 96;

    if (activeTotal == 0) {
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
    } else {
        const float startScroll = std::max(0.0f, ctx.carouselFocusX - 2.0f);
        int drawX = marginX - static_cast<int>((startScroll - std::floor(startScroll)) * (baseSize + slotGap));
        const int firstIdx = static_cast<int>(std::floor(startScroll));
        const int lastIdx = std::min(activeTotal - 1, firstIdx + maxCarouselVisible + 1);

        for (int i = firstIdx; i <= lastIdx; ++i) {
            const bool isSel = (i == ctx.selectedItemIndex);
            const float dist = std::fabs(static_cast<float>(i) - ctx.carouselFocusX);
            const float expand = std::clamp(1.0f - dist, 0.0f, 1.0f);
            const int size = baseSize + static_cast<int>((selSize - baseSize) * expand);

            SDL_Rect card{drawX, carouselY + (selSize - size) / 2, size, size};
            if (isSel) {
                drawAmbientGlowRect(ctx.renderer, card, 20, theme.accentGlow);
            }
            drawRoundedRectFilled(ctx.renderer, card, 18, theme.surface);

            SDL_Texture* tex = ctx.imageCache
                ? ctx.imageCache->getOrRequest(ImageKind::Icon, *list[i])
                : nullptr;
            if (tex) {
                SDL_Rect inner{card.x + 4, card.y + 4, card.w - 8, card.h - 8};
                SDL_RenderCopy(ctx.renderer, tex, nullptr, &inner);
            } else {
                drawUiIcon(ctx.renderer, UiIcon::Artwork, card.x + card.w / 2, card.y + card.h / 2, size / 3, theme.textMuted);
            }

            if (isSel) {
                drawRoundedRectOutline(ctx.renderer, card, 18, 3, theme.accent);
            } else {
                drawRoundedRectOutline(ctx.renderer, card, 18, 1, SDL_Color{255, 255, 255, 42});
            }

            drawX += size + slotGap;
            if (drawX > ctx.logicalW) break;
        }

        // 4) Logo / título oficial + botão "Jogar" + menu de opções ("...")
        const int heroInfoY = ctx.docked ? 430 : 300;
        SDL_Texture* logoTex = ctx.imageCache
            ? ctx.imageCache->getOrRequest(ImageKind::Logo, *selected)
            : nullptr;

        if (logoTex) {
            const int lw = ctx.docked ? 520 : 380;
            const int lh = ctx.docked ? 195 : 142;
            SDL_Rect lRect{marginX, heroInfoY - 18, lw, lh};
            SDL_RenderCopy(ctx.renderer, logoTex, nullptr, &lRect);
        } else {
            drawText(ctx.renderer, ctx.fontLarge, selected->name, marginX, heroInfoY + 18, theme.textPrimary, false, ctx.logicalW - marginX * 2 - 80);
            drawText(ctx.renderer, ctx.fontSmall, selected->author, marginX, heroInfoY + 72, theme.textMuted, false, 600);
        }

        const int btnY = ctx.docked ? 660 : 480;
        SDL_Rect playBtn{marginX, btnY, ctx.docked ? 240 : 196, ctx.docked ? 66 : 56};
        drawAmbientGlowRect(ctx.renderer, playBtn, 32, theme.accentGlow);
        drawRoundedRectFilled(ctx.renderer, playBtn, 32, theme.accent);
        drawText(ctx.renderer, ctx.fontMedium, "Jogar", playBtn.x + playBtn.w / 2, playBtn.y + (playBtn.h - 32) / 2, SDL_Color{10, 14, 22, 255}, true);

        SDL_Rect moreBtn{playBtn.x + playBtn.w + 18, btnY, playBtn.h, playBtn.h};
        drawRoundedRectFilled(ctx.renderer, moreBtn, playBtn.h / 2, theme.surfaceActive);
        drawRoundedRectOutline(ctx.renderer, moreBtn, playBtn.h / 2, 1, theme.border);
        drawText(ctx.renderer, ctx.fontMedium, "...", moreBtn.x + moreBtn.w / 2, moreBtn.y + (moreBtn.h - 34) / 2, theme.textPrimary, true);
    }

    // 5) Toast temporário
    if (!ctx.toastMessage.empty() && SDL_GetTicks() < ctx.toastExpireTicks) {
        SDL_Rect toast{marginX, ctx.logicalH - 122, ctx.docked ? 640 : 520, 44};
        drawRoundedRectFilled(ctx.renderer, toast, 12, SDL_Color{18, 26, 40, 235});
        drawRoundedRectOutline(ctx.renderer, toast, 12, 1, theme.accent);
        drawText(ctx.renderer, ctx.fontSmall, ctx.toastMessage, toast.x + 18, toast.y + 11, theme.textPrimary, false, toast.w - 36);
    }

    // 6) Rodapé exclusivo com botões oficiais do Nintendo Switch
    const int hy = ctx.logicalH - 50;
    int nextX = marginX;
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "A", "Jogar", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "X", "Opcoes", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "L/R", "Abas", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "ZR", "Biblioteca", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "Y", "RAM", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "-", "Temas", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "+", "Controle", nextX, hy, theme.textMuted, &nextX);

    // 7) Drawer do menu de opções ("...")
    if (ctx.optionsMenuOpen) {
        SDL_SetRenderDrawBlendMode(ctx.renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(ctx.renderer, 0, 0, 0, 145);
        SDL_Rect dim{0, 0, ctx.logicalW, ctx.logicalH};
        SDL_RenderFillRect(ctx.renderer, &dim);

        const int mw = ctx.docked ? 520 : 440;
        const int mh = 424;
        const int mx = (ctx.logicalW - mw) / 2;
        const int my = (ctx.logicalH - mh) / 2;
        SDL_Rect modal{mx, my, mw, mh};
        drawRoundedRectFilled(ctx.renderer, modal, 20, theme.surface);
        drawRoundedRectOutline(ctx.renderer, modal, 20, 2, theme.border);
        drawText(ctx.renderer, ctx.fontMedium, "Opcoes", mx + 28, my + 22, theme.textPrimary);

        for (int i = 0; i < 6; ++i) {
            const bool sel = (i == ctx.optionsMenuIndex);
            SDL_Rect item{mx + 20, my + 72 + i * 54, mw - 40, 46};
            drawRoundedRectFilled(ctx.renderer, item, 12, sel ? theme.surfaceActive : SDL_Color{12, 16, 26, 120});
            if (sel) drawRoundedRectOutline(ctx.renderer, item, 12, 2, theme.accent);
            drawText(ctx.renderer, ctx.fontSmall, kOptionsLabels[i], item.x + 18, item.y + 12, sel ? theme.textPrimary : theme.textMuted);
        }
    }
}

} // namespace sl
