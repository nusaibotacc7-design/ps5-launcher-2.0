#include "ui/keyboard.hpp"
#include "sistema/logger.hpp"

#include <switch.h>
#include <vector>

namespace sl {

bool promptNativeKeyboard(
    const char* headerText,
    const char* subText,
    const std::string& initialText,
    size_t maxLen,
    std::string& outResult
) {
    outResult.clear();
    SwkbdConfig kbd{};
    Result rc = swkbdCreate(&kbd, 0);
    if (R_FAILED(rc)) {
        logResult("swkbd", "swkbdCreate", rc);
        return false;
    }

    swkbdConfigMakePresetDefault(&kbd);
    if (headerText) swkbdConfigSetHeaderText(&kbd, headerText);
    if (subText) swkbdConfigSetSubText(&kbd, subText);
    if (!initialText.empty()) swkbdConfigSetInitialText(&kbd, initialText.c_str());
    swkbdConfigSetStringLenMax(&kbd, static_cast<u32>(maxLen));

    std::vector<char> buf(maxLen + 1, '\0');
    rc = swkbdShow(&kbd, buf.data(), buf.size());
    swkbdClose(&kbd);

    if (R_FAILED(rc)) {
        return false; // Usuário cancelou ou applet fechado
    }
    outResult = std::string(buf.data());
    return true;
}

} // namespace sl
