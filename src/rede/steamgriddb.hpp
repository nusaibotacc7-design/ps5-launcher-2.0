#pragma once

#include "imagens/sd_storage.hpp"
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace sl {

struct SgdbGame {
    int64_t id = 0;
    std::string name;
    int releaseYear = 0;
};

struct SgdbAsset {
    int64_t id = 0;
    int width = 0;
    int height = 0;
    std::string mime;
    std::string url;
    std::string thumbUrl;
};

struct SgdbPageResult {
    std::vector<SgdbAsset> items;
    bool hasMore = false;
};

// Consulta jogos por nome via SteamGridDB API v2 (requer chave opcional em steamgriddb.ini)
bool sgdbSearchGames(
    const std::string& apiKey,
    const std::string& query,
    std::vector<SgdbGame>& outGames,
    std::string& outError,
    std::atomic<bool>* cancelFlag = nullptr
);

// Busca artes em dimensões adequadas à tela do Switch, com paginação
bool sgdbFetchAssets(
    const std::string& apiKey,
    int64_t gameId,
    ImageKind kind,
    int page,
    SgdbPageResult& outPage,
    std::string& outError,
    std::atomic<bool>* cancelFlag = nullptr
);

} // namespace sl
