#include "ui/screen_diag.hpp"
#include "core/memory_budget.hpp"
#include "imagens/image_cache.hpp"
#include "sistema/logger.hpp"
#include "ui/text_renderer.hpp"

#include <algorithm>
#include <cstdio>

namespace sl {

namespace {

void formatBytes(size_t bytes, char* out, size_t outSize) {
    if (bytes >= 1024U * 1024U) {
        std::snprintf(out, outSize, "%.2f MiB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    } else if (bytes >= 1024U) {
        std::snprintf(out, outSize, "%.1f KiB", static_cast<double>(bytes) / 1024.0);
    } else {
        std::snprintf(out, outSize, "%zu B", bytes);
    }
}

} // namespace

void updateAndRenderDiag(AppContext& ctx, u64 kDown) {
    if (kDown & (HidNpadButton_B | HidNpadButton_Y)) {
        ctx.currentScreen = ctx.returnScreen;
        return;
    }

    if (kDown & HidNpadButton_X) {
        if (ctx.imageCache) {
            ctx.imageCache->clear();
        }
        clearTextCache();
        logInfo("diag", "Limpeza manual de caches acionada pelo painel de diagnostico");
    }

    // Mantém uploads fluindo caso haja jobs concluídos
    if (ctx.imageCache) {
        ctx.imageCache->pumpUploads(ctx.renderer, 2);
    }

    const MemorySnapshot snap = MemoryBudget::instance().snapshot();

    SDL_SetRenderDrawColor(ctx.renderer, 10, 14, 22, 255);
    SDL_RenderClear(ctx.renderer);

    const int marginX = ctx.docked ? 92 : 56;
    const int contentW = ctx.logicalW - marginX * 2;

    SDL_Rect header{0, 0, ctx.logicalW, ctx.docked ? 104 : 84};
    SDL_SetRenderDrawColor(ctx.renderer, 16, 22, 34, 255);
    SDL_RenderFillRect(ctx.renderer, &header);

    drawText(
        ctx.renderer,
        ctx.fontMedium,
        "Diagnostico de Memoria e Caches",
        marginX,
        ctx.docked ? 34 : 26,
        SDL_Color{240, 244, 250, 255}
    );

    drawText(
        ctx.renderer,
        ctx.fontSmall,
        envIsHomebrew() ? "Modo: Homebrew (.nro)" : "Modo: Menu HOME (qlaunch)",
        ctx.logicalW - marginX - 250,
        ctx.docked ? 40 : 32,
        SDL_Color{150, 166, 192, 255}
    );

    // Resumo RAM do processo (svcGetInfo)
    const int summaryY = (ctx.docked ? 128 : 104);
    SDL_Rect summaryBox{marginX, summaryY, contentW, ctx.docked ? 116 : 94};
    SDL_SetRenderDrawColor(ctx.renderer, 18, 26, 42, 255);
    SDL_RenderFillRect(ctx.renderer, &summaryBox);
    SDL_SetRenderDrawColor(ctx.renderer, 42, 58, 86, 255);
    SDL_RenderDrawRect(ctx.renderer, &summaryBox);

    if (snap.system.queriedFromKernel) {
        char totalBuf[32]{};
        char usedBuf[32]{};
        char freeBuf[32]{};
        char cacheBuf[32]{};
        formatBytes(static_cast<size_t>(snap.system.totalProcessBytes), totalBuf, sizeof(totalBuf));
        formatBytes(static_cast<size_t>(snap.system.usedProcessBytes), usedBuf, sizeof(usedBuf));
        formatBytes(static_cast<size_t>(snap.system.freeProcessBytes), freeBuf, sizeof(freeBuf));
        formatBytes(snap.totalTrackedCacheBytes, cacheBuf, sizeof(cacheBuf));

        char line1[160]{};
        char line2[160]{};
        std::snprintf(
            line1,
            sizeof(line1),
            "RAM Livre: %s    |    RAM Usada: %s    |    Total Processo: %s",
            freeBuf,
            usedBuf,
            totalBuf
        );
        std::snprintf(
            line2,
            sizeof(line2),
            "Caches rastreados: %s  /  Teto global: 48.00 MiB    |    %s",
            cacheBuf,
            ctx.docked ? "1080p TV" : "720p Portatil"
        );
        drawText(ctx.renderer, ctx.fontSmall, line1, marginX + 24, summaryY + 20, SDL_Color{232, 240, 250, 255});
        drawText(ctx.renderer, ctx.fontSmall, line2, marginX + 24, summaryY + 54, SDL_Color{156, 174, 200, 255});
    } else {
        char cacheBuf[32]{};
        formatBytes(snap.totalTrackedCacheBytes, cacheBuf, sizeof(cacheBuf));
        char line[160]{};
        std::snprintf(line, sizeof(line), "svcGetInfo indisponivel neste ambiente  |  Caches: %s", cacheBuf);
        drawText(ctx.renderer, ctx.fontSmall, line, marginX + 24, summaryY + 34, SDL_Color{216, 224, 238, 255});
    }

    // Tabela por cache com barra de ocupação
    int rowY = summaryY + (ctx.docked ? 148 : 118);
    const int rowH = ctx.docked ? 76 : 60;
    const int rowGap = ctx.docked ? 14 : 10;

    for (size_t i = 0; i < static_cast<size_t>(CacheBucket::Count); ++i) {
        const auto& b = snap.buckets[i];
        SDL_Rect row{marginX, rowY, contentW, rowH};
        SDL_SetRenderDrawColor(ctx.renderer, 16, 22, 36, 255);
        SDL_RenderFillRect(ctx.renderer, &row);

        char usedBuf[32]{};
        char maxBuf[32]{};
        formatBytes(b.bytes, usedBuf, sizeof(usedBuf));
        formatBytes(b.maxBytes, maxBuf, sizeof(maxBuf));

        char meta[160]{};
        std::snprintf(
            meta,
            sizeof(meta),
            "%s / %s    |    %zu / %zu itens    |    Hits: %zu  Miss: %zu  Evict: %zu",
            usedBuf,
            maxBuf,
            b.items,
            b.maxItems,
            b.hits,
            b.misses,
            b.evictions
        );

        drawText(
            ctx.renderer,
            ctx.fontSmall,
            b.name,
            marginX + 20,
            rowY + 8,
            SDL_Color{232, 238, 248, 255}
        );

        drawText(
            ctx.renderer,
            ctx.fontSmall,
            meta,
            marginX + 220,
            rowY + 8,
            SDL_Color{156, 174, 200, 255},
            false,
            contentW - 240
        );

        const int barX = marginX + 20;
        const int barY = rowY + rowH - 20;
        const int barW = contentW - 40;
        const int barH = 10;

        SDL_Rect track{barX, barY, barW, barH};
        SDL_SetRenderDrawColor(ctx.renderer, 30, 40, 58, 255);
        SDL_RenderFillRect(ctx.renderer, &track);

        const double ratio = (b.maxBytes > 0)
            ? std::min(1.0, static_cast<double>(b.bytes) / static_cast<double>(b.maxBytes))
            : 0.0;
        const int fillW = static_cast<int>(ratio * barW);
        if (fillW > 0) {
            SDL_Rect fill{barX, barY, fillW, barH};
            if (ratio > 0.90) {
                SDL_SetRenderDrawColor(ctx.renderer, 230, 57, 70, 255);
            } else if (ratio > 0.70) {
                SDL_SetRenderDrawColor(ctx.renderer, 245, 158, 11, 255);
            } else {
                SDL_SetRenderDrawColor(ctx.renderer, 56, 161, 105, 255);
            }
            SDL_RenderFillRect(ctx.renderer, &fill);
        }

        rowY += rowH + rowGap;
    }

    SDL_Rect footer{0, ctx.logicalH - 58, ctx.logicalW, 58};
    SDL_SetRenderDrawColor(ctx.renderer, 16, 22, 34, 255);
    SDL_RenderFillRect(ctx.renderer, &footer);

    drawText(
        ctx.renderer,
        ctx.fontSmall,
        "(X) Limpar caches agora    (B / Y) Voltar    (+) Sair",
        marginX,
        ctx.logicalH - 41,
        SDL_Color{168, 180, 200, 255}
    );
}

} // namespace sl
