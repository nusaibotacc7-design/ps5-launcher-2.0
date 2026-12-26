#include "ui/screen_home.hpp"
#include "sistema/title_scanner.hpp"
#include "ui/text_renderer.hpp"

#include <algorithm>
#include <cstdio>

namespace sl {

void updateAndRenderHome(AppContext& ctx, u64 kDown) {
    // Alternância de abas: Jogos / Homebrews
    if (kDown & (HidNpadButton_L | HidNpadButton_ZL)) {
        ctx.activeTab = HomeTab::Jogos;
        ctx.selectedItemIndex = 0;
        ctx.scrollOffset = 0;
    } else if (kDown & (HidNpadButton_R | HidNpadButton_ZR)) {
        ctx.activeTab = HomeTab::Homebrews;
        ctx.selectedItemIndex = 0;
        ctx.scrollOffset = 0;
    } else if (kDown & HidNpadButton_X) {
        scanAllEntries(ctx);
    } else if ((kDown & HidNpadButton_B) && !ctx.profiles.empty()) {
        ctx.currentScreen = ScreenId::ProfileSelect;
        return;
    }

    const std::vector<GameEntry>& list = (ctx.activeTab == HomeTab::Jogos) ? ctx.titles : ctx.homebrews;
    const int total = static_cast<int>(list.size());
    const int visibleRows = ctx.docked ? 12 : 8;

    if (total > 0) {
        if (kDown & HidNpadButton_AnyDown) {
            ctx.selectedItemIndex = (ctx.selectedItemIndex + 1) % total;
        } else if (kDown & HidNpadButton_AnyUp) {
            ctx.selectedItemIndex = (ctx.selectedItemIndex - 1 + total) % total;
        }

        if (ctx.selectedItemIndex < ctx.scrollOffset) {
            ctx.scrollOffset = ctx.selectedItemIndex;
        } else if (ctx.selectedItemIndex >= ctx.scrollOffset + visibleRows) {
            ctx.scrollOffset = ctx.selectedItemIndex - visibleRows + 1;
        }
        ctx.scrollOffset = std::max(0, ctx.scrollOffset);
    }

    // Fundo azul-escuro minimalista (1280x720 ou 1920x1080 lógico)
    SDL_SetRenderDrawColor(ctx.renderer, 14, 24, 42, 255);
    SDL_RenderClear(ctx.renderer);

    const int marginX = ctx.docked ? 84 : 56;
    const int headerH = ctx.docked ? 112 : 88;

    SDL_Rect headerBar{0, 0, ctx.logicalW, headerH};
    SDL_SetRenderDrawColor(ctx.renderer, 10, 16, 28, 255);
    SDL_RenderFillRect(ctx.renderer, &headerBar);

    SDL_Color activeColor{255, 255, 255, 255};
    SDL_Color inactiveColor{132, 146, 168, 255};

    // Abas no topo esquerdo
    char tabJogos[64]{};
    char tabHb[64]{};
    std::snprintf(tabJogos, sizeof(tabJogos), "Jogos (%zu)", ctx.titles.size());
    std::snprintf(tabHb, sizeof(tabHb), "Homebrews (%zu)", ctx.homebrews.size());

    const int tabY = ctx.docked ? 38 : 28;
    drawText(
        ctx.renderer,
        ctx.fontMedium,
        tabJogos,
        marginX,
        tabY,
        ctx.activeTab == HomeTab::Jogos ? activeColor : inactiveColor
    );
    drawText(
        ctx.renderer,
        ctx.fontMedium,
        tabHb,
        marginX + (ctx.docked ? 240 : 190),
        tabY,
        ctx.activeTab == HomeTab::Homebrews ? activeColor : inactiveColor
    );

    // Sublinhado da aba ativa
    SDL_Rect tabLine{
        ctx.activeTab == HomeTab::Jogos ? marginX : marginX + (ctx.docked ? 240 : 190),
        headerH - 4,
        ctx.docked ? 170 : 145,
        4
    };
    SDL_SetRenderDrawColor(ctx.renderer, 230, 57, 70, 255);
    SDL_RenderFillRect(ctx.renderer, &tabLine);

    // Perfil selecionado no topo direito
    if (!ctx.profiles.empty()) {
        const auto& user = ctx.profiles[ctx.selectedProfileIndex];
        const int avSize = ctx.docked ? 56 : 46;
        const int avX = ctx.logicalW - marginX - avSize;
        const int avY = (headerH - avSize) / 2;
        SDL_Rect avRect{avX, avY, avSize, avSize};
        if (user.avatar) {
            SDL_RenderCopy(ctx.renderer, user.avatar, nullptr, &avRect);
        } else {
            SDL_SetRenderDrawColor(ctx.renderer, 42, 54, 76, 255);
            SDL_RenderFillRect(ctx.renderer, &avRect);
        }
        drawText(
            ctx.renderer,
            ctx.fontSmall,
            user.nickname,
            avX - 180,
            avY + (avSize - 24) / 2,
            SDL_Color{216, 224, 238, 255},
            false,
            165
        );
    }

    // Lista de itens
    const int listTop = headerH + 34;
    const int rowH = ctx.docked ? 62 : 56;
    const int rowGap = 8;
    const int contentW = ctx.logicalW - marginX * 2;

    if (total == 0) {
        const char* emptyMsg = (ctx.activeTab == HomeTab::Jogos)
            ? "Nenhum jogo instalado encontrado via ns:am."
            : "Nenhum homebrew (.nro) encontrado em sdmc:/switch/.";
        drawText(
            ctx.renderer,
            ctx.fontMedium,
            emptyMsg,
            ctx.logicalW / 2,
            ctx.logicalH / 2 - 20,
            SDL_Color{180, 192, 212, 255},
            true
        );
        drawText(
            ctx.renderer,
            ctx.fontSmall,
            "Pressione (X) para atualizar a lista.",
            ctx.logicalW / 2,
            ctx.logicalH / 2 + 24,
            SDL_Color{132, 146, 168, 255},
            true
        );
    } else {
        const int endIdx = std::min(total, ctx.scrollOffset + visibleRows);
        for (int i = ctx.scrollOffset; i < endIdx; ++i) {
            const int rowPos = i - ctx.scrollOffset;
            const int y = listTop + rowPos * (rowH + rowGap);
            const bool selected = (i == ctx.selectedItemIndex);

            SDL_Rect rowRect{marginX, y, contentW, rowH};
            if (selected) {
                SDL_SetRenderDrawColor(ctx.renderer, 30, 46, 76, 255);
                SDL_RenderFillRect(ctx.renderer, &rowRect);
                SDL_SetRenderDrawColor(ctx.renderer, 230, 57, 70, 255);
                SDL_RenderDrawRect(ctx.renderer, &rowRect);
            } else {
                SDL_SetRenderDrawColor(ctx.renderer, 18, 28, 48, 255);
                SDL_RenderFillRect(ctx.renderer, &rowRect);
            }

            const auto& entry = list[i];
            drawText(
                ctx.renderer,
                ctx.fontSmall,
                entry.name,
                marginX + 20,
                y + 10,
                selected ? SDL_Color{255, 255, 255, 255} : SDL_Color{216, 224, 238, 255},
                false,
                contentW - 280
            );

            drawText(
                ctx.renderer,
                ctx.fontSmall,
                entry.author,
                marginX + 20,
                y + 32,
                SDL_Color{132, 146, 168, 255},
                false,
                contentW - 280
            );

            if (entry.kind == EntryKind::Title && entry.titleId != 0) {
                char idBuf[24]{};
                std::snprintf(idBuf, sizeof(idBuf), "%016lX", static_cast<unsigned long>(entry.titleId));
                drawText(
                    ctx.renderer,
                    ctx.fontSmall,
                    idBuf,
                    marginX + contentW - 230,
                    y + 18,
                    SDL_Color{116, 134, 162, 255}
                );
            } else {
                drawText(
                    ctx.renderer,
                    ctx.fontSmall,
                    ".NRO",
                    marginX + contentW - 84,
                    y + 18,
                    SDL_Color{116, 134, 162, 255}
                );
            }
        }
    }

    // Rodapé com símbolos oficiais de botões do Nintendo Switch
    SDL_Rect footerBar{0, ctx.logicalH - 58, ctx.logicalW, 58};
    SDL_SetRenderDrawColor(ctx.renderer, 10, 16, 28, 255);
    SDL_RenderFillRect(ctx.renderer, &footerBar);

    const char* footerHint = ctx.profiles.empty()
        ? "(L / R) Abas    (X) Atualizar lista    (+) Sair"
        : "(L / R) Abas    (X) Atualizar lista    (B) Trocar perfil    (+) Sair";

    drawText(
        ctx.renderer,
        ctx.fontSmall,
        footerHint,
        marginX,
        ctx.logicalH - 41,
        SDL_Color{168, 180, 200, 255}
    );

    drawText(
        ctx.renderer,
        ctx.fontSmall,
        ctx.docked ? "1080p TV" : "720p Portatil",
        ctx.logicalW - marginX - 140,
        ctx.logicalH - 41,
        SDL_Color{126, 142, 168, 255}
    );
}

} // namespace sl
