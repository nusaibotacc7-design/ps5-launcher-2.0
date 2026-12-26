#pragma once

#include <cstddef>
#include <functional>
#include <list>
#include <unordered_map>
#include <utility>

namespace sl {

struct CacheStats {
    size_t items = 0;
    size_t bytes = 0;
    size_t maxItems = 0;
    size_t maxBytes = 0;
    size_t hits = 0;
    size_t misses = 0;
    size_t evictions = 0;
};

// Cache LRU genérico com tetos rígidos de quantidade e bytes.
// Não depende de SDL2/libnx para permitir testes unitários diretos no host.
template <typename Key, typename Value>
class LruCache {
public:
    using EvictCallback = std::function<void(const Key&, Value&, size_t)>;

    LruCache(size_t maxItems, size_t maxBytes, EvictCallback onEvict = nullptr)
        : maxItems_(maxItems), maxBytes_(maxBytes), onEvict_(std::move(onEvict)) {}

    ~LruCache() {
        clear();
    }

    LruCache(const LruCache&) = delete;
    LruCache& operator=(const LruCache&) = delete;

    // Retorna ponteiro para o valor e promove para o topo (MRU), ou nullptr se ausente
    Value* get(const Key& key) {
        auto it = index_.find(key);
        if (it == index_.end()) {
            ++misses_;
            return nullptr;
        }
        ++hits_;
        order_.splice(order_.begin(), order_, it->second);
        return &it->second->value;
    }

    const Value* peek(const Key& key) const {
        auto it = index_.find(key);
        if (it == index_.end()) return nullptr;
        return &it->second->value;
    }

    bool contains(const Key& key) const {
        return index_.find(key) != index_.end();
    }

    // Insere ou substitui um item respeitando os limites rígidos.
    // Se o item isoladamente exceder maxBytes_, recusa sem corromper entradas existentes.
    bool put(const Key& key, Value value, size_t bytes) {
        if (maxItems_ == 0 || bytes > maxBytes_) {
            if (onEvict_) {
                onEvict_(key, value, bytes);
            }
            return false;
        }

        // Remove versão anterior se já existir
        auto existing = index_.find(key);
        if (existing != index_.end()) {
            Entry& old = *existing->second;
            currentBytes_ -= old.bytes;
            if (onEvict_) {
                onEvict_(old.key, old.value, old.bytes);
            }
            order_.erase(existing->second);
            index_.erase(existing);
        }

        // Despeja LRU até haver espaço em quantidade e bytes
        while (!order_.empty() &&
               (order_.size() >= maxItems_ || currentBytes_ + bytes > maxBytes_)) {
            evictBack();
        }

        order_.push_front(Entry{key, std::move(value), bytes});
        index_[key] = order_.begin();
        currentBytes_ += bytes;
        return true;
    }

    bool erase(const Key& key) {
        auto it = index_.find(key);
        if (it == index_.end()) return false;
        Entry& entry = *it->second;
        currentBytes_ -= entry.bytes;
        if (onEvict_) {
            onEvict_(entry.key, entry.value, entry.bytes);
        }
        order_.erase(it->second);
        index_.erase(it);
        return true;
    }

    // Reduz o cache para caber em targetBytes (útil em pressão de memória)
    size_t trimToBytes(size_t targetBytes) {
        size_t removed = 0;
        while (!order_.empty() && currentBytes_ > targetBytes) {
            evictBack();
            ++removed;
        }
        return removed;
    }

    void clear() {
        while (!order_.empty()) {
            Entry& entry = order_.back();
            if (onEvict_) {
                onEvict_(entry.key, entry.value, entry.bytes);
            }
            order_.pop_back();
        }
        index_.clear();
        currentBytes_ = 0;
    }

    CacheStats stats() const {
        return CacheStats{
            order_.size(),
            currentBytes_,
            maxItems_,
            maxBytes_,
            hits_,
            misses_,
            evictions_
        };
    }

    void resetCounters() {
        hits_ = 0;
        misses_ = 0;
        evictions_ = 0;
    }

private:
    struct Entry {
        Key key;
        Value value;
        size_t bytes = 0;
    };

    void evictBack() {
        Entry& tail = order_.back();
        currentBytes_ -= tail.bytes;
        if (onEvict_) {
            onEvict_(tail.key, tail.value, tail.bytes);
        }
        index_.erase(tail.key);
        order_.pop_back();
        ++evictions_;
    }

    size_t maxItems_ = 0;
    size_t maxBytes_ = 0;
    size_t currentBytes_ = 0;
    size_t hits_ = 0;
    size_t misses_ = 0;
    size_t evictions_ = 0;
    EvictCallback onEvict_;

    std::list<Entry> order_;
    std::unordered_map<Key, typename std::list<Entry>::iterator> index_;
};

} // namespace sl
