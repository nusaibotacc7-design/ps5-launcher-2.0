#pragma once

#include <string>

namespace sl {

// Abre o teclado virtual nativo do Nintendo Switch (swkbd)
bool promptNativeKeyboard(
    const char* headerText,
    const char* subText,
    const std::string& initialText,
    size_t maxLen,
    std::string& outResult
);

} // namespace sl
