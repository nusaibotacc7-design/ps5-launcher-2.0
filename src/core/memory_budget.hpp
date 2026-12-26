#pragma once

#include <cstddef>
#include <cstdint>

namespace sl {

enum class CacheBucket : size_t {
    Hero = 0,
    Icons = 1,
    Logos = 2,
    TextAtlas = 3,
    Avatars = 4,
    Audio = 5,
    Count = 6
};

// Limites rígidos alinhados ao orçamento aprovado de 48 MiB para qlaunch
constexpr size_t kMiB = 1024U * 1024U;
constexpr size_t kBudgetTotalHardCap   = 48U * kMiB;
constexpr size_t kBudgetHeroMaxBytes   = 8U * kMiB;
constexpr size_t kBudgetHeroMaxItems   = 2;
constexpr size_t kBudgetIconsMaxBytes  = 5U * kMiB;
constexpr size_t kBudgetIconsMaxItems  = 16; // 16 residentes (4 slots extras para trânsito)
constexpr size_t kBudgetLogosMaxBytes  = 2560U * 1024U; // 2,5 MiB
constexpr size_t kBudgetLogosMaxItems  = 3;
constexpr size_t kBudgetTextMaxBytes   = 2560U * 1024U; // 2,5 MiB
constexpr size_t kBudgetTextMaxItems   = 64;
constexpr size_t kBudgetAvatarMaxBytes = 1536U * 1024U; // 1,5 MiB
constexpr size_t kBudgetAvatarMaxItems = 8;
constexpr size_t kBudgetAudioMaxBytes  = 4U * kMiB;
constexpr size_t kBudgetAudioMaxItems  = 12;

struct BucketSnapshot {
    const char* name = "";
    size_t items = 0;
    size_t bytes = 0;
    size_t maxItems = 0;
    size_t maxBytes = 0;
    size_t hits = 0;
    size_t misses = 0;
    size_t evictions = 0;
};

struct SystemMemoryInfo {
    uint64_t totalProcessBytes = 0;
    uint64_t usedProcessBytes = 0;
    uint64_t freeProcessBytes = 0;
    uint64_t heapRegionBytes = 0;
    bool queriedFromKernel = false;
};

struct MemorySnapshot {
    SystemMemoryInfo system;
    BucketSnapshot buckets[static_cast<size_t>(CacheBucket::Count)]{};
    size_t totalTrackedCacheBytes = 0;
};

class MemoryBudget {
public:
    static MemoryBudget& instance();

    void updateBucket(
        CacheBucket bucket,
        size_t items,
        size_t bytes,
        size_t hits,
        size_t misses,
        size_t evictions
    );

    void setSimpleUsage(CacheBucket bucket, size_t items, size_t bytes);
    BucketSnapshot getBucket(CacheBucket bucket) const;
    MemorySnapshot snapshot() const;

    static const char* bucketName(CacheBucket bucket);
    static size_t bucketMaxBytes(CacheBucket bucket);
    static size_t bucketMaxItems(CacheBucket bucket);
    static SystemMemoryInfo querySystemMemory();

private:
    MemoryBudget();
    BucketSnapshot buckets_[static_cast<size_t>(CacheBucket::Count)]{};
};

} // namespace sl
