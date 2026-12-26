#include "rede/http_client.hpp"
#include "imagens/sd_storage.hpp"
#include "sistema/logger.hpp"

#include <curl/curl.h>
#include <cstdio>
#include <cstring>

#ifdef __SWITCH__
#include <switch.h>
#endif

namespace sl {

namespace {

bool g_socketReady = false;
bool g_curlReady = false;
constexpr const char* kUserAgent = "SwitchLauncher/1.0 (Nintendo Switch; libnx)";
constexpr const char* kCaBundlePath = "sdmc:/switch/SwitchLauncher/cacert.pem";

struct MemoryWriteCtx {
    std::vector<uint8_t>* buf = nullptr;
    size_t maxBytes = 0;
    bool exceeded = false;
};

size_t writeToMemoryCb(void* ptr, size_t size, size_t nmemb, void* userdata) {
    const size_t total = size * nmemb;
    auto* ctx = static_cast<MemoryWriteCtx*>(userdata);
    if (!ctx || !ctx->buf) return 0;
    if (ctx->buf->size() + total > ctx->maxBytes) {
        ctx->exceeded = true;
        return 0;
    }
    const auto* bytes = static_cast<const uint8_t*>(ptr);
    ctx->buf->insert(ctx->buf->end(), bytes, bytes + total);
    return total;
}

int cancelProgressCb(void* clientp, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    auto* cancelFlag = static_cast<std::atomic<bool>*>(clientp);
    if (cancelFlag && cancelFlag->load()) {
        return 1; // Aborta transferência imediatamente
    }
    return 0;
}

void applyCommonCurlOpts(CURL* curl, const std::string& url, std::atomic<bool>* cancelFlag) {
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERAGENT, kUserAgent);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 25L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    if (fileExists(kCaBundlePath)) {
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(curl, CURLOPT_CAINFO, kCaBundlePath);
    } else {
        // Consoles Switch frequentemente não trazem CA bundle no sistema
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    }

    if (cancelFlag) {
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, cancelProgressCb);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, cancelFlag);
    }
}

std::string formatCurlError(CURLcode code, long httpStatus) {
    if (code == CURLE_ABORTED_BY_CALLBACK) {
        return "Operacao cancelada";
    }
    if (code == CURLE_OPERATION_TIMEDOUT) {
        return "Tempo esgotado na conexao com o servidor";
    }
    if (code == CURLE_COULDNT_RESOLVE_HOST) {
        return "Falha de DNS (verifique a conexao Wi-Fi do console)";
    }
    if (code == CURLE_COULDNT_CONNECT) {
        return "Nao foi possivel conectar ao servidor";
    }
    if (code != CURLE_OK) {
        return std::string("Erro de rede: ") + curl_easy_strerror(code);
    }
    if (httpStatus == 401 || httpStatus == 403) {
        return "Acesso negado (HTTP " + std::to_string(httpStatus) + "). Verifique a chave em steamgriddb.ini";
    }
    if (httpStatus == 404) {
        return "Recurso nao encontrado (HTTP 404)";
    }
    if (httpStatus == 429) {
        return "Limite de requisicoes atingido (HTTP 429). Tente novamente em instantes";
    }
    return "Erro HTTP " + std::to_string(httpStatus);
}

} // namespace

bool httpInit() {
    if (g_curlReady) return true;

#ifdef __SWITCH__
    if (!g_socketReady) {
        Result rc = socketInitializeDefault();
        if (R_SUCCEEDED(rc)) {
            g_socketReady = true;
        } else {
            logResult("rede", "socketInitializeDefault", rc);
            return false;
        }
    }
#else
    g_socketReady = true;
#endif

    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
        logError("rede", "curl_global_init falhou");
        return false;
    }
    g_curlReady = true;
    logInfo("rede", "Cliente HTTP (libcurl) inicializado");
    return true;
}

void httpShutdown() {
    if (g_curlReady) {
        curl_global_cleanup();
        g_curlReady = false;
    }
#ifdef __SWITCH__
    if (g_socketReady) {
        socketExit();
        g_socketReady = false;
    }
#else
    g_socketReady = false;
#endif
}

std::string urlEncode(const std::string& value) {
    static const char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(value.size() * 2);
    for (unsigned char c : value) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else if (c == ' ') {
            out.append("%20");
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4) & 0xF]);
            out.push_back(kHex[c & 0xF]);
        }
    }
    return out;
}

HttpResponse httpGet(
    const std::string& url,
    const std::string& bearerToken,
    size_t maxBytes,
    std::atomic<bool>* cancelFlag
) {
    HttpResponse resp{};
    if (!g_curlReady && !httpInit()) {
        resp.error = "Subsistema de rede indisponivel";
        return resp;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        resp.error = "Falha ao alocar handle libcurl";
        return resp;
    }

    MemoryWriteCtx wctx{&resp.body, maxBytes, false};
    applyCommonCurlOpts(curl, url, cancelFlag);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeToMemoryCb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &wctx);

    struct curl_slist* headers = nullptr;
    if (!bearerToken.empty()) {
        const std::string auth = "Authorization: Bearer " + bearerToken;
        headers = curl_slist_append(headers, auth.c_str());
        headers = curl_slist_append(headers, "Accept: application/json");
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    }

    const CURLcode code = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &resp.statusCode);

    if (headers) curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (wctx.exceeded) {
        resp.body.clear();
        resp.error = "Resposta excede o limite de memoria permitido";
        return resp;
    }
    if (code != CURLE_OK || resp.statusCode < 200 || resp.statusCode >= 300) {
        resp.error = formatCurlError(code, resp.statusCode);
        return resp;
    }
    return resp;
}

bool httpDownloadImageAtomic(
    const std::string& url,
    const std::string& finalPath,
    size_t maxBytes,
    bool preserveOriginalBackup,
    std::atomic<bool>* cancelFlag,
    std::string& outError
) {
    outError.clear();
    const HttpResponse resp = httpGet(url, "", maxBytes, cancelFlag);
    if (!resp.ok()) {
        outError = resp.error;
        logWarn("rede", "Download falhou (" + url + "): " + outError);
        return false;
    }
    if (!writeFileAtomic(finalPath, resp.body.data(), resp.body.size(), true, preserveOriginalBackup, outError)) {
        logWarn("rede", "Gravacao atomica falhou (" + finalPath + "): " + outError);
        return false;
    }
    return true;
}

} // namespace sl
