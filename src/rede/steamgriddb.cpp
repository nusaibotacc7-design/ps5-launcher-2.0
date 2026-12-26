#include "rede/steamgriddb.hpp"
#include "rede/http_client.hpp"

#include <jansson.h>
#include <cstdio>

namespace sl {

namespace {

constexpr const char* kBaseApi = "https://www.steamgriddb.com/api/v2";
constexpr size_t kMaxJsonBytes = 512U * 1024U; // 512 KiB teto para resposta JSON

const char* endpointForKind(ImageKind kind) {
    switch (kind) {
        case ImageKind::Icon: return "grids";
        case ImageKind::Logo: return "logos";
        case ImageKind::Hero: return "heroes";
    }
    return "grids";
}

const char* queryParamsForKind(ImageKind kind) {
    switch (kind) {
        // Pede tamanhos adequados ao Switch (evita imagens 4K/8K desnecessárias)
        case ImageKind::Icon: return "dimensions=512x512,600x900&types=static";
        case ImageKind::Logo: return "types=static";
        case ImageKind::Hero: return "dimensions=1920x1080,1600x650&types=static";
    }
    return "types=static";
}

bool ensureKey(const std::string& apiKey, std::string& outError) {
    if (apiKey.empty()) {
        outError = "Chave opcional ausente. Crie sdmc:/switch/SwitchLauncher/steamgriddb.ini com api_key=SUA_CHAVE ou use imagens do cartao SD.";
        return false;
    }
    return true;
}

} // namespace

bool sgdbSearchGames(
    const std::string& apiKey,
    const std::string& query,
    std::vector<SgdbGame>& outGames,
    std::string& outError,
    std::atomic<bool>* cancelFlag
) {
    outGames.clear();
    outError.clear();
    if (!ensureKey(apiKey, outError)) return false;
    if (query.empty()) {
        outError = "Digite um termo de busca valido";
        return false;
    }

    const std::string url = std::string(kBaseApi) + "/search/autocomplete/" + urlEncode(query);
    const HttpResponse resp = httpGet(url, apiKey, kMaxJsonBytes, cancelFlag);
    if (!resp.ok()) {
        outError = resp.error;
        return false;
    }

    json_error_t jerr{};
    json_t* root = json_loadb(reinterpret_cast<const char*>(resp.body.data()), resp.body.size(), 0, &jerr);
    if (!root) {
        outError = std::string("Resposta JSON invalida: ") + jerr.text;
        return false;
    }

    const bool success = json_is_true(json_object_get(root, "success"));
    json_t* data = json_object_get(root, "data");
    if (!success || !json_is_array(data)) {
        json_decref(root);
        outError = "SteamGridDB retornou erro ou formato inesperado";
        return false;
    }

    const size_t count = json_array_size(data);
    for (size_t i = 0; i < count && outGames.size() < 16; ++i) {
        json_t* item = json_array_get(data, i);
        if (!json_is_object(item)) continue;
        json_t* idVal = json_object_get(item, "id");
        json_t* nameVal = json_object_get(item, "name");
        if (!json_is_integer(idVal) || !json_is_string(nameVal)) continue;

        SgdbGame g{};
        g.id = static_cast<int64_t>(json_integer_value(idVal));
        g.name = json_string_value(nameVal);
        json_t* rel = json_object_get(item, "release_date");
        if (json_is_integer(rel)) {
            // Timestamp Unix -> ano aproximado
            const int64_t ts = static_cast<int64_t>(json_integer_value(rel));
            if (ts > 0) g.releaseYear = static_cast<int>(1970 + ts / 31557600LL);
        }
        outGames.push_back(std::move(g));
    }

    json_decref(root);
    if (outGames.empty()) {
        outError = "Nenhum jogo encontrado no SteamGridDB para \"" + query + "\"";
        return false;
    }
    return true;
}

bool sgdbFetchAssets(
    const std::string& apiKey,
    int64_t gameId,
    ImageKind kind,
    int page,
    SgdbPageResult& outPage,
    std::string& outError,
    std::atomic<bool>* cancelFlag
) {
    outPage.items.clear();
    outPage.hasMore = false;
    outError.clear();
    if (!ensureKey(apiKey, outError)) return false;

    char urlBuf[256]{};
    std::snprintf(
        urlBuf,
        sizeof(urlBuf),
        "%s/%s/game/%lld?%s&page=%d",
        kBaseApi,
        endpointForKind(kind),
        static_cast<long long>(gameId),
        queryParamsForKind(kind),
        page < 0 ? 0 : page
    );

    const HttpResponse resp = httpGet(urlBuf, apiKey, kMaxJsonBytes, cancelFlag);
    if (!resp.ok()) {
        outError = resp.error;
        return false;
    }

    json_error_t jerr{};
    json_t* root = json_loadb(reinterpret_cast<const char*>(resp.body.data()), resp.body.size(), 0, &jerr);
    if (!root) {
        outError = std::string("Resposta JSON invalida: ") + jerr.text;
        return false;
    }

    const bool success = json_is_true(json_object_get(root, "success"));
    json_t* data = json_object_get(root, "data");
    if (!success || !json_is_array(data)) {
        json_decref(root);
        outError = "SteamGridDB retornou erro ao listar artes";
        return false;
    }

    const size_t total = json_array_size(data);
    for (size_t i = 0; i < total && outPage.items.size() < 24; ++i) {
        json_t* item = json_array_get(data, i);
        if (!json_is_object(item)) continue;

        json_t* urlVal = json_object_get(item, "url");
        if (!json_is_string(urlVal)) continue;

        SgdbAsset a{};
        json_t* idVal = json_object_get(item, "id");
        if (json_is_integer(idVal)) a.id = static_cast<int64_t>(json_integer_value(idVal));
        json_t* wVal = json_object_get(item, "width");
        if (json_is_integer(wVal)) a.width = static_cast<int>(json_integer_value(wVal));
        json_t* hVal = json_object_get(item, "height");
        if (json_is_integer(hVal)) a.height = static_cast<int>(json_integer_value(hVal));
        json_t* mimeVal = json_object_get(item, "mime");
        if (json_is_string(mimeVal)) a.mime = json_string_value(mimeVal);

        a.url = json_string_value(urlVal);
        json_t* thumbVal = json_object_get(item, "thumb");
        a.thumbUrl = json_is_string(thumbVal) ? json_string_value(thumbVal) : a.url;

        outPage.items.push_back(std::move(a));
    }

    // SteamGridDB retorna até 50 itens por página
    outPage.hasMore = (total >= 24);
    json_decref(root);

    if (outPage.items.empty()) {
        outError = "Nenhuma arte encontrada nesta pagina.";
        return false;
    }
    return true;
}

} // namespace sl
