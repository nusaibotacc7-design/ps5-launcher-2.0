#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sl {

struct HttpResponse {
    long statusCode = 0;
    std::vector<uint8_t> body;
    std::string error;
    bool ok() const { return error.empty() && statusCode >= 200 && statusCode < 300; }
};

// Inicializa socket + libcurl uma única vez (seguro com libnx)
bool httpInit();
void httpShutdown();

// GET com limite estrito de bytes (uso exclusivo em worker thread, nunca na UI!)
HttpResponse httpGet(
    const std::string& url,
    const std::string& bearerToken,
    size_t maxBytes,
    std::atomic<bool>* cancelFlag = nullptr
);

// Download direto para arquivo temporário (.tmp) -> validação -> substituição atômica.
// Em qualquer erro, preserva o arquivo final existente intacto e preenche outError.
bool httpDownloadImageAtomic(
    const std::string& url,
    const std::string& finalPath,
    size_t maxBytes,
    bool preserveOriginalBackup,
    std::atomic<bool>* cancelFlag,
    std::string& outError
);

std::string urlEncode(const std::string& value);

} // namespace sl
