#pragma once

#include "core/app_state.hpp"
#include "core/lru_cache.hpp"
#include "imagens/image_processor.hpp"
#include "imagens/sd_storage.hpp"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>

namespace sl {

struct CachedTexture {
    SDL_Texture* texture = nullptr;
    uint32_t width = 0;
    uint32_t height = 0;
};

class ImageCache {
public:
    explicit ImageCache(bool sdmcAvailable, bool nsAvailable);
    ~ImageCache();

    ImageCache(const ImageCache&) = delete;
    ImageCache& operator=(const ImageCache&) = delete;

    void start();
    void shutdown();

    // Retorna textura pronta se estiver em cache (não bloqueia a UI).
    // Se ausente, agenda carregamento em background na worker thread.
    SDL_Texture* getOrRequest(ImageKind kind, const GameEntry& entry);

    // Pré-carrega somente a janela visível de ícones + item selecionado e vizinhos imediatos
    void prefetchWindow(const std::vector<GameEntry>& entries, int selectedIndex, int scrollOffset, int visibleRows);

    // Executa na thread principal: envia no máximo maxPerFrame texturas decodificadas para a GPU
    void pumpUploads(SDL_Renderer* renderer, int maxPerFrame = 2);

    // Libera imediatamente todas as texturas e pendentes (ex: fechar tela ou pressão de RAM)
    void clear();

    // Remove uma textura específica da memória e força recarga do SD
    void invalidate(ImageKind kind, const std::string& entryKey);

    // Último erro legível para diagnóstico / interface
    std::string lastError() const;

private:
    struct DecodeJob {
        ImageKind kind = ImageKind::Icon;
        std::string key;
        uint64_t titleId = 0;
        std::string path;
    };

    struct CompletedJob {
        ImageKind kind = ImageKind::Icon;
        std::string key;
        DecodedImage image;
        bool ok = false;
        std::string error;
    };

    void workerLoop();
    bool processJob(const DecodeJob& job, CompletedJob& out);
    void enqueueJob(const DecodeJob& job);
    void syncBudgets();
    LruCache<std::string, CachedTexture>& cacheFor(ImageKind kind);

    std::string baseDir_ = "sdmc:/switch/SwitchLauncher";
    bool sdmcAvailable_ = false;
    bool nsAvailable_ = false;

    LruCache<std::string, CachedTexture> icons_;
    LruCache<std::string, CachedTexture> logos_;
    LruCache<std::string, CachedTexture> heroes_;

    std::atomic<bool> stopRequested_{false};
    std::thread worker_;
    std::mutex queueMutex_;
    std::condition_variable queueCv_;
    std::deque<DecodeJob> pendingJobs_;
    std::unordered_set<std::string> inFlightKeys_;

    std::mutex completedMutex_;
    std::deque<CompletedJob> completedJobs_;

    mutable std::mutex errorMutex_;
    std::string lastError_;
};

} // namespace sl
