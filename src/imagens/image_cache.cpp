#include "imagens/image_cache.hpp"
#include "core/memory_budget.hpp"
#include "sistema/logger.hpp"

#include <algorithm>
#include <cstdio>
#include <memory>

namespace sl {

namespace {

constexpr size_t kMaxEncodedSourceBytes = 4U * 1024U * 1024U; // 4 MiB teto de leitura compactada
constexpr size_t kMaxSlpxReadBytes = 4U * 1024U * 1024U;      // 1280x720x4 + 16B < 4 MiB
constexpr size_t kMaxPendingQueue = 12;
constexpr u32 kNroMagic = 0x304F524E;
constexpr u32 kAssetMagic = 0x54455341;

std::string fullKey(ImageKind kind, const std::string& entryKey) {
    return std::string(imageKindFolder(kind)) + "/" + entryKey;
}

bool extractNativeTitleIcon(u64 titleId, std::vector<uint8_t>& outJpeg) {
    outJpeg.clear();
    if (titleId == 0) return false;

    auto ctrl = std::make_unique<NsApplicationControlData>();
    if (!ctrl) return false;

    u64 actualSize = 0;
    Result rc = nsGetApplicationControlData(
        NsApplicationControlSource_Storage,
        titleId,
        ctrl.get(),
        sizeof(NsApplicationControlData),
        &actualSize
    );
    if (R_FAILED(rc) || actualSize <= sizeof(NacpStruct)) {
        if (R_FAILED(rc)) {
            logResult("imagens", "nsGetApplicationControlData(icon)", rc);
        }
        return false;
    }

    const size_t iconSize = static_cast<size_t>(actualSize) - sizeof(NacpStruct);
    if (iconSize == 0 || iconSize > sizeof(ctrl->icon)) {
        return false;
    }

    outJpeg.assign(ctrl->icon, ctrl->icon + iconSize);
    return isValidImageBytes(outJpeg.data(), outJpeg.size());
}

bool extractNroIcon(const std::string& path, std::vector<uint8_t>& outIcon) {
    outIcon.clear();
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;

    if (std::fseek(f, 0, SEEK_END) != 0) {
        std::fclose(f);
        return false;
    }
    const long fileSize = std::ftell(f);
    if (fileSize < 0x80) {
        std::fclose(f);
        return false;
    }

    u32 nroMagic = 0;
    u32 nroSize = 0;
    if (std::fseek(f, 0x10, SEEK_SET) != 0 ||
        std::fread(&nroMagic, sizeof(nroMagic), 1, f) != 1 ||
        std::fseek(f, 0x18, SEEK_SET) != 0 ||
        std::fread(&nroSize, sizeof(nroSize), 1, f) != 1) {
        std::fclose(f);
        return false;
    }
    if (nroMagic != kNroMagic || static_cast<long>(nroSize) + 0x38 > fileSize) {
        std::fclose(f);
        return false;
    }

    u32 assetMagic = 0;
    u64 iconOffset = 0;
    u64 iconSize = 0;
    if (std::fseek(f, static_cast<long>(nroSize), SEEK_SET) != 0 ||
        std::fread(&assetMagic, sizeof(assetMagic), 1, f) != 1 ||
        std::fseek(f, static_cast<long>(nroSize) + 0x08, SEEK_SET) != 0 ||
        std::fread(&iconOffset, sizeof(iconOffset), 1, f) != 1 ||
        std::fread(&iconSize, sizeof(iconSize), 1, f) != 1) {
        std::fclose(f);
        return false;
    }
    if (assetMagic != kAssetMagic || iconSize == 0 || iconSize > 1024U * 1024U) {
        std::fclose(f);
        return false;
    }

    const long absOff = static_cast<long>(nroSize) + static_cast<long>(iconOffset);
    if (absOff < 0 || absOff + static_cast<long>(iconSize) > fileSize) {
        std::fclose(f);
        return false;
    }

    outIcon.resize(static_cast<size_t>(iconSize));
    const bool ok = (std::fseek(f, absOff, SEEK_SET) == 0 && std::fread(outIcon.data(), 1, outIcon.size(), f) == outIcon.size());
    std::fclose(f);
    if (!ok || !isValidImageBytes(outIcon.data(), outIcon.size())) {
        outIcon.clear();
        return false;
    }
    return true;
}

void destroyCachedTexture(const std::string&, CachedTexture& entry, size_t) {
    if (entry.texture) {
        SDL_DestroyTexture(entry.texture);
        entry.texture = nullptr;
    }
}

} // namespace

ImageCache::ImageCache(bool sdmcAvailable, bool nsAvailable)
    : sdmcAvailable_(sdmcAvailable),
      nsAvailable_(nsAvailable),
      // Reserva 1 MiB de folga dentro dos 5 MiB de miniaturas para buffers em trânsito
      icons_(kBudgetIconsMaxItems, 4U * kMiB, destroyCachedTexture),
      logos_(kBudgetLogosMaxItems, kBudgetLogosMaxBytes, destroyCachedTexture),
      heroes_(kBudgetHeroMaxItems, kBudgetHeroMaxBytes, destroyCachedTexture) {
    syncBudgets();
}

ImageCache::~ImageCache() {
    shutdown();
}

void ImageCache::start() {
    if (worker_.joinable()) return;
    stopRequested_.store(false);
    worker_ = std::thread(&ImageCache::workerLoop, this);
    logInfo("imagens", "Worker thread de decodificacao e cache SD iniciada");
}

void ImageCache::shutdown() {
    if (worker_.joinable()) {
        stopRequested_.store(true);
        queueCv_.notify_all();
        worker_.join();
        logInfo("imagens", "Worker thread de imagens encerrada");
    }
    clear();
}

LruCache<std::string, CachedTexture>& ImageCache::cacheFor(ImageKind kind) {
    switch (kind) {
        case ImageKind::Icon: return icons_;
        case ImageKind::Logo: return logos_;
        case ImageKind::Hero: return heroes_;
    }
    return icons_;
}

void ImageCache::syncBudgets() {
    const CacheStats sIcons = icons_.stats();
    MemoryBudget::instance().updateBucket(
        CacheBucket::Icons, sIcons.items, sIcons.bytes, sIcons.hits, sIcons.misses, sIcons.evictions
    );
    const CacheStats sLogos = logos_.stats();
    MemoryBudget::instance().updateBucket(
        CacheBucket::Logos, sLogos.items, sLogos.bytes, sLogos.hits, sLogos.misses, sLogos.evictions
    );
    const CacheStats sHero = heroes_.stats();
    MemoryBudget::instance().updateBucket(
        CacheBucket::Hero, sHero.items, sHero.bytes, sHero.hits, sHero.misses, sHero.evictions
    );
}

void ImageCache::enqueueJob(const DecodeJob& job) {
    const std::string fKey = fullKey(job.kind, job.key);
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        if (inFlightKeys_.count(fKey) > 0) {
            return;
        }
        // Descarta job mais antigo se fila encher durante rolagem muito rápida
        while (pendingJobs_.size() >= kMaxPendingQueue) {
            const DecodeJob dropped = std::move(pendingJobs_.front());
            pendingJobs_.pop_front();
            inFlightKeys_.erase(fullKey(dropped.kind, dropped.key));
        }
        pendingJobs_.push_back(job);
        inFlightKeys_.insert(fKey);
    }
    queueCv_.notify_one();
}

SDL_Texture* ImageCache::getOrRequest(ImageKind kind, const GameEntry& entry) {
    const std::string key = makeEntryKey(entry.titleId, entry.path);
    auto& cache = cacheFor(kind);
    if (CachedTexture* hit = cache.get(key)) {
        syncBudgets();
        return hit->texture;
    }

    syncBudgets();
    enqueueJob(DecodeJob{kind, key, entry.titleId, entry.path});
    return nullptr;
}

void ImageCache::prefetchWindow(
    const std::vector<GameEntry>& entries,
    int selectedIndex,
    int scrollOffset,
    int visibleRows
) {
    if (entries.empty()) return;

    const int total = static_cast<int>(entries.size());
    const int start = std::max(0, scrollOffset - 1);
    const int end = std::min(total - 1, scrollOffset + visibleRows);

    // Ícones visíveis na tela (limitado ao orçamento rígido)
    for (int i = start; i <= end; ++i) {
        const std::string key = makeEntryKey(entries[i].titleId, entries[i].path);
        if (!icons_.contains(key)) {
            enqueueJob(DecodeJob{ImageKind::Icon, key, entries[i].titleId, entries[i].path});
        }
    }

    // Hero e Logo apenas do item selecionado e vizinhos imediatos
    const int clampedSel = std::clamp(selectedIndex, 0, total - 1);
    for (int delta : {0, 1, -1}) {
        const int idx = clampedSel + delta;
        if (idx < 0 || idx >= total) continue;
        const std::string key = makeEntryKey(entries[idx].titleId, entries[idx].path);
        if (delta == 0 && !heroes_.contains(key)) {
            enqueueJob(DecodeJob{ImageKind::Hero, key, entries[idx].titleId, entries[idx].path});
        }
        if (!logos_.contains(key)) {
            enqueueJob(DecodeJob{ImageKind::Logo, key, entries[idx].titleId, entries[idx].path});
        }
    }
}

void ImageCache::pumpUploads(SDL_Renderer* renderer, int maxPerFrame) {
    if (!renderer || maxPerFrame <= 0) return;

    int uploaded = 0;
    while (uploaded < maxPerFrame) {
        CompletedJob done{};
        {
            std::lock_guard<std::mutex> lock(completedMutex_);
            if (completedJobs_.empty()) break;
            done = std::move(completedJobs_.front());
            completedJobs_.pop_front();
        }

        if (done.ok && done.image.width > 0 && done.image.height > 0 && !done.image.rgba.empty()) {
            SDL_Texture* tex = SDL_CreateTexture(
                renderer,
                SDL_PIXELFORMAT_RGBA32,
                SDL_TEXTUREACCESS_STATIC,
                static_cast<int>(done.image.width),
                static_cast<int>(done.image.height)
            );
            if (tex) {
                SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
                const int pitch = static_cast<int>(done.image.width) * 4;
                if (SDL_UpdateTexture(tex, nullptr, done.image.rgba.data(), pitch) == 0) {
                    const size_t bytes = done.image.rgba.size();
                    cacheFor(done.kind).put(
                        done.key,
                        CachedTexture{tex, done.image.width, done.image.height},
                        bytes
                    );
                } else {
                    SDL_DestroyTexture(tex);
                    logError("imagens", std::string("SDL_UpdateTexture falhou: ") + SDL_GetError());
                }
            } else {
                // Em caso de OOM de GPU, tenta liberar cache antigo sem apagar arquivos do SD
                logWarn("imagens", std::string("SDL_CreateTexture falhou; liberando cache antigo: ") + SDL_GetError());
                cacheFor(done.kind).trimToBytes(0);
            }
        } else if (!done.ok && !done.error.empty()) {
            std::lock_guard<std::mutex> errLock(errorMutex_);
            lastError_ = done.error;
        }

        {
            std::lock_guard<std::mutex> lock(queueMutex_);
            inFlightKeys_.erase(fullKey(done.kind, done.key));
        }

        ++uploaded;
    }

    if (uploaded > 0) {
        syncBudgets();
    }
}

void ImageCache::clear() {
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        pendingJobs_.clear();
        inFlightKeys_.clear();
    }
    {
        std::lock_guard<std::mutex> lock(completedMutex_);
        completedJobs_.clear();
    }
    icons_.clear();
    logos_.clear();
    heroes_.clear();
    syncBudgets();
}

void ImageCache::invalidate(ImageKind kind, const std::string& entryKey) {
    cacheFor(kind).erase(entryKey);
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        inFlightKeys_.erase(fullKey(kind, entryKey));
    }
    syncBudgets();
}

std::string ImageCache::lastError() const {
    std::lock_guard<std::mutex> lock(errorMutex_);
    return lastError_;
}

void ImageCache::workerLoop() {
    while (!stopRequested_.load()) {
        DecodeJob job{};
        {
            std::unique_lock<std::mutex> lock(queueMutex_);
            queueCv_.wait(lock, [this]() {
                return stopRequested_.load() || !pendingJobs_.empty();
            });
            if (stopRequested_.load()) break;
            job = std::move(pendingJobs_.front());
            pendingJobs_.pop_front();
        }

        CompletedJob completed{};
        completed.kind = job.kind;
        completed.key = job.key;
        completed.ok = processJob(job, completed);

        {
            std::lock_guard<std::mutex> lock(completedMutex_);
            completedJobs_.push_back(std::move(completed));
        }
    }
}

bool ImageCache::processJob(const DecodeJob& job, CompletedJob& out) {
    // 1. Tenta cache pré-redimensionado SLPX no SD (instantâneo, zero spike de RAM)
    if (sdmcAvailable_) {
        const std::string cachePath = buildCachePath(baseDir_, job.kind, job.key);
        if (fileExists(cachePath)) {
            std::vector<uint8_t> slpxBytes;
            std::string readErr;
            if (readFileBounded(cachePath, kMaxSlpxReadBytes, slpxBytes, readErr)) {
                if (decodeSlpx(slpxBytes.data(), slpxBytes.size(), out.image, out.error)) {
                    return true;
                }
                logWarn("imagens", "Cache SLPX invalido, sera regerado: " + cachePath);
            }
        }
    }

    // 2. Tenta imagem personalizada salva pelo usuário no SD
    std::vector<uint8_t> encodedBytes;
    if (sdmcAvailable_) {
        const std::string customPath = findCustomImagePath(baseDir_, job.kind, job.key);
        if (!customPath.empty()) {
            std::string readErr;
            if (readFileBounded(customPath, kMaxEncodedSourceBytes, encodedBytes, readErr)) {
                if (decodeAndResizeImage(encodedBytes.data(), encodedBytes.size(), job.kind, out.image, out.error)) {
                    const std::vector<uint8_t> slpx = encodeSlpx(out.image);
                    std::string writeErr;
                    if (!slpx.empty() && !writeFileAtomic(buildCachePath(baseDir_, job.kind, job.key), slpx.data(), slpx.size(), true, false, writeErr)) {
                        logWarn("imagens", "Falha ao gravar cache personalizado no SD: " + writeErr);
                    }
                    return true;
                }
                logWarn("imagens", "Imagem customizada invalida (" + customPath + "): " + out.error);
            }
        }
    }

    // 3. Fallback nativo apenas para Icon: extrai do sistema (ns:am) ou do .nro (ASET)
    if (job.kind != ImageKind::Icon) {
        return false;
    }

    encodedBytes.clear();
    if (job.titleId != 0 && nsAvailable_) {
        extractNativeTitleIcon(job.titleId, encodedBytes);
    } else if (!job.path.empty() && sdmcAvailable_) {
        extractNroIcon(job.path, encodedBytes);
    }

    if (encodedBytes.empty()) {
        return false;
    }

    if (!decodeAndResizeImage(encodedBytes.data(), encodedBytes.size(), ImageKind::Icon, out.image, out.error)) {
        logWarn("imagens", "Falha ao decodificar icone nativo: " + out.error);
        return false;
    }

    // Persiste versão já redimensionada (256x256) no cache do SD uma única vez
    if (sdmcAvailable_) {
        const std::vector<uint8_t> slpx = encodeSlpx(out.image);
        std::string writeErr;
        if (!slpx.empty() && !writeFileAtomic(buildCachePath(baseDir_, ImageKind::Icon, job.key), slpx.data(), slpx.size(), true, false, writeErr)) {
            logWarn("imagens", "Falha ao salvar cache do icone no SD: " + writeErr);
        }
    }

    return true;
}

} // namespace sl
