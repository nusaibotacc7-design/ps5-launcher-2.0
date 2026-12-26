#include "core/memory_budget.hpp"

#include <mutex>

#ifdef __SWITCH__
#include <switch.h>
#endif

namespace sl {

namespace {
std::mutex g_budgetMutex;
} // namespace

MemoryBudget::MemoryBudget() {
    for (size_t i = 0; i < static_cast<size_t>(CacheBucket::Count); ++i) {
        const auto b = static_cast<CacheBucket>(i);
        buckets_[i].name = bucketName(b);
        buckets_[i].maxBytes = bucketMaxBytes(b);
        buckets_[i].maxItems = bucketMaxItems(b);
    }
}

MemoryBudget& MemoryBudget::instance() {
    static MemoryBudget inst;
    return inst;
}

const char* MemoryBudget::bucketName(CacheBucket bucket) {
    switch (bucket) {
        case CacheBucket::Hero: return "Fundos (Hero)";
        case CacheBucket::Icons: return "Miniaturas";
        case CacheBucket::Logos: return "Logos";
        case CacheBucket::TextAtlas: return "Fontes / Textos";
        case CacheBucket::Avatars: return "Avatares";
        case CacheBucket::Audio: return "Audio";
        case CacheBucket::Count: break;
    }
    return "Desconhecido";
}

size_t MemoryBudget::bucketMaxBytes(CacheBucket bucket) {
    switch (bucket) {
        case CacheBucket::Hero: return kBudgetHeroMaxBytes;
        case CacheBucket::Icons: return kBudgetIconsMaxBytes;
        case CacheBucket::Logos: return kBudgetLogosMaxBytes;
        case CacheBucket::TextAtlas: return kBudgetTextMaxBytes;
        case CacheBucket::Avatars: return kBudgetAvatarMaxBytes;
        case CacheBucket::Audio: return kBudgetAudioMaxBytes;
        case CacheBucket::Count: break;
    }
    return 0;
}

size_t MemoryBudget::bucketMaxItems(CacheBucket bucket) {
    switch (bucket) {
        case CacheBucket::Hero: return kBudgetHeroMaxItems;
        case CacheBucket::Icons: return kBudgetIconsMaxItems;
        case CacheBucket::Logos: return kBudgetLogosMaxItems;
        case CacheBucket::TextAtlas: return kBudgetTextMaxItems;
        case CacheBucket::Avatars: return kBudgetAvatarMaxItems;
        case CacheBucket::Audio: return kBudgetAudioMaxItems;
        case CacheBucket::Count: break;
    }
    return 0;
}

void MemoryBudget::updateBucket(
    CacheBucket bucket,
    size_t items,
    size_t bytes,
    size_t hits,
    size_t misses,
    size_t evictions
) {
    const size_t idx = static_cast<size_t>(bucket);
    if (idx >= static_cast<size_t>(CacheBucket::Count)) return;
    std::lock_guard<std::mutex> lock(g_budgetMutex);
    buckets_[idx].items = items;
    buckets_[idx].bytes = bytes;
    buckets_[idx].hits = hits;
    buckets_[idx].misses = misses;
    buckets_[idx].evictions = evictions;
}

void MemoryBudget::setSimpleUsage(CacheBucket bucket, size_t items, size_t bytes) {
    const size_t idx = static_cast<size_t>(bucket);
    if (idx >= static_cast<size_t>(CacheBucket::Count)) return;
    std::lock_guard<std::mutex> lock(g_budgetMutex);
    buckets_[idx].items = items;
    buckets_[idx].bytes = bytes;
}

BucketSnapshot MemoryBudget::getBucket(CacheBucket bucket) const {
    const size_t idx = static_cast<size_t>(bucket);
    if (idx >= static_cast<size_t>(CacheBucket::Count)) return BucketSnapshot{};
    std::lock_guard<std::mutex> lock(g_budgetMutex);
    return buckets_[idx];
}

MemorySnapshot MemoryBudget::snapshot() const {
    MemorySnapshot snap{};
    snap.system = querySystemMemory();
    std::lock_guard<std::mutex> lock(g_budgetMutex);
    for (size_t i = 0; i < static_cast<size_t>(CacheBucket::Count); ++i) {
        snap.buckets[i] = buckets_[i];
        snap.totalTrackedCacheBytes += buckets_[i].bytes;
    }
    return snap;
}

SystemMemoryInfo MemoryBudget::querySystemMemory() {
    SystemMemoryInfo info{};
#ifdef __SWITCH__
    u64 total = 0;
    u64 used = 0;
    u64 heap = 0;
    const Result rcTotal = svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    const Result rcUsed = svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&heap, InfoType_HeapRegionSize, CUR_PROCESS_HANDLE, 0);
    if (R_SUCCEEDED(rcTotal) && R_SUCCEEDED(rcUsed)) {
        info.totalProcessBytes = total;
        info.usedProcessBytes = used;
        info.freeProcessBytes = (total > used) ? (total - used) : 0;
        info.heapRegionBytes = heap;
        info.queriedFromKernel = true;
    }
#endif
    return info;
}

} // namespace sl
