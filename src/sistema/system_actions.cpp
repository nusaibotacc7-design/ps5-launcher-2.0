#include "sistema/system_actions.hpp"
#include "sistema/logger.hpp"

#include <cstdio>
#include <ctime>

namespace sl {

namespace {

const char* kWeekdaysPt[7] = {
    "Domingo", "Segunda", "Terca", "Quarta", "Quinta", "Sexta", "Sabado"
};

const char* kMonthsPt[12] = {
    "jan", "fev", "mar", "abr", "mai", "jun",
    "jul", "ago", "set", "out", "nov", "dez"
};

std::string formatRcHex(Result rc) {
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "0x%X", rc);
    return buf;
}

bool launchBasicLibraryApplet(AppletId id, const char* label, std::string& outError) {
    AppletHolder holder{};
    Result rc = appletCreateLibraryApplet(&holder, id, LibAppletMode_AllForeground);
    if (R_FAILED(rc)) {
        logResult("applet", label, rc);
        outError = std::string("Falha ao abrir ") + label + " (" + formatRcHex(rc) + ").";
        return false;
    }

    LibAppletArgs args{};
    libappletArgsCreate(&args, 1);
    rc = libappletArgsPush(&args, &holder);
    if (R_FAILED(rc)) {
        logResult("applet", "libappletArgsPush", rc);
        appletHolderClose(&holder);
        outError = std::string("Falha ao preparar ") + label + " (" + formatRcHex(rc) + ").";
        return false;
    }

    rc = appletHolderStart(&holder);
    if (R_FAILED(rc)) {
        logResult("applet", "appletHolderStart", rc);
        appletHolderClose(&holder);
        outError = std::string("Nao foi possivel iniciar ") + label + " (" + formatRcHex(rc) + ").";
        return false;
    }

    appletHolderJoin(&holder);
    appletHolderClose(&holder);
    logInfo("applet", std::string(label) + " encerrado");
    return true;
}

} // namespace

void initExtraSystemServices(AppContext& ctx) {
    Result rc = psmInitialize();
    if (R_SUCCEEDED(rc)) {
        ctx.psmReady = true;
    } else {
        logResult("sistema", "psmInitialize", rc);
    }

    rc = spsmInitialize();
    if (R_SUCCEEDED(rc)) {
        ctx.spsmReady = true;
    } else {
        logResult("sistema", "spsmInitialize", rc);
    }

    ctx.isQlaunchMode = (appletGetAppletType() == AppletType_SystemApplet);
}

void shutdownExtraSystemServices(AppContext& ctx) {
    if (ctx.spsmReady) {
        spsmExit();
        ctx.spsmReady = false;
    }
    if (ctx.psmReady) {
        psmExit();
        ctx.psmReady = false;
    }
}

std::string getFirmwareVersionString() {
    Result rc = setsysInitialize();
    if (R_FAILED(rc)) {
        logResult("setsys", "setsysInitialize", rc);
        return "Indisponivel";
    }
    SetSysFirmwareVersion ver{};
    rc = setsysGetFirmwareVersion(&ver);
    setsysExit();
    if (R_FAILED(rc)) {
        logResult("setsys", "setsysGetFirmwareVersion", rc);
        return "Desconhecido";
    }
    return std::string(ver.display_version);
}

bool getBatteryPercent(const AppContext& ctx, int& outPercent) {
    outPercent = -1;
    if (!ctx.psmReady) return false;
    u32 pct = 0;
    const Result rc = psmGetBatteryChargePercentage(&pct);
    if (R_FAILED(rc)) {
        logResult("psm", "psmGetBatteryChargePercentage", rc);
        return false;
    }
    outPercent = static_cast<int>(pct > 100 ? 100 : pct);
    return true;
}

uint64_t readCurrentClockEpoch(const AppContext& ctx) {
    if (ctx.timeReady) {
        u64 now = 0;
        const Result rc = timeGetCurrentTime(TimeType_LocalSystemClock, &now);
        if (R_SUCCEEDED(rc) && now > 0) {
            return static_cast<uint64_t>(now);
        }
    }
    const std::time_t fallback = std::time(nullptr);
    return fallback > 0 ? static_cast<uint64_t>(fallback) : 0ULL;
}

void formatClockDateTime(const AppContext& ctx, std::string& outTime, std::string& outDate) {
    const uint64_t epoch = readCurrentClockEpoch(ctx);
    const std::time_t tt = static_cast<std::time_t>(epoch);
    struct tm tmBuf{};
    struct tm* ptm = gmtime_r(&tt, &tmBuf);
    if (!ptm) {
        outTime = "--:--";
        outDate = "";
        return;
    }

    char timeBuf[16]{};
    std::snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d", ptm->tm_hour, ptm->tm_min);
    outTime = timeBuf;

    const int wd = (ptm->tm_wday >= 0 && ptm->tm_wday < 7) ? ptm->tm_wday : 0;
    const int mo = (ptm->tm_mon >= 0 && ptm->tm_mon < 12) ? ptm->tm_mon : 0;
    char dateBuf[64]{};
    std::snprintf(dateBuf, sizeof(dateBuf), "%s, %d de %s", kWeekdaysPt[wd], ptm->tm_mday, kMonthsPt[mo]);
    outDate = dateBuf;
}

bool openSystemAlbum(std::string& outError) {
    return launchBasicLibraryApplet(AppletId_LibraryAppletPhotoViewer, "Album de capturas", outError);
}

bool openSystemControllers(std::string& outError) {
    return launchBasicLibraryApplet(AppletId_LibraryAppletController, "Controles", outError);
}

void triggerVibrationPulse(bool enabled, float strength, uint32_t durationMs) {
    if (!enabled) return;

    HidNpadIdType targetId = HidNpadIdType_Handheld;
    HidNpadStyleTag targetStyle = HidNpadStyleTag_NpadHandheld;

    const u32 handheldStyle = hidGetNpadStyleSet(HidNpadIdType_Handheld);
    if (handheldStyle & HidNpadStyleTag_NpadHandheld) {
        targetId = HidNpadIdType_Handheld;
        targetStyle = HidNpadStyleTag_NpadHandheld;
    } else {
        const u32 p1Style = hidGetNpadStyleSet(HidNpadIdType_No1);
        if (p1Style & HidNpadStyleTag_NpadFullKey) {
            targetId = HidNpadIdType_No1;
            targetStyle = HidNpadStyleTag_NpadFullKey;
        } else if (p1Style & HidNpadStyleTag_NpadJoyDual) {
            targetId = HidNpadIdType_No1;
            targetStyle = HidNpadStyleTag_NpadJoyDual;
        } else {
            return;
        }
    }

    HidVibrationDeviceHandle handles[2]{};
    const Result initRc = hidInitializeVibrationDevices(handles, 2, targetId, targetStyle);
    if (R_FAILED(initRc)) {
        logResult("hid", "hidInitializeVibrationDevices", initRc);
        return;
    }

    const float amp = (strength < 0.0f) ? 0.0f : (strength > 1.0f ? 1.0f : strength);
    HidVibrationValue onValues[2]{};
    HidVibrationValue offValues[2]{};
    for (int i = 0; i < 2; ++i) {
        onValues[i].amp_low = amp;
        onValues[i].freq_low = 160.0f;
        onValues[i].amp_high = amp * 0.7f;
        onValues[i].freq_high = 320.0f;

        offValues[i].amp_low = 0.0f;
        offValues[i].freq_low = 160.0f;
        offValues[i].amp_high = 0.0f;
        offValues[i].freq_high = 320.0f;
    }

    hidSendVibrationValues(handles, onValues, 2);
    svcSleepThread(static_cast<s64>(durationMs) * 1000000LL);
    hidSendVibrationValues(handles, offValues, 2);
}

bool requestSystemSleep(std::string& outError) {
    outError.clear();
    const Result rc = appletStartSleepSequence(true);
    if (R_FAILED(rc)) {
        logResult("power", "appletStartSleepSequence", rc);
        outError = "Modo de repouso indisponivel neste modo (" + formatRcHex(rc) + ").";
        return false;
    }
    return true;
}

bool requestSystemReboot(const AppContext& ctx, std::string& outError) {
    outError.clear();
    if (!ctx.spsmReady) {
        outError = "Servico spsm indisponivel para reiniciar o console.";
        return false;
    }
    const Result rc = spsmShutdown(true);
    if (R_FAILED(rc)) {
        logResult("power", "spsmShutdown(reboot)", rc);
        outError = "Falha ao reiniciar (" + formatRcHex(rc) + ").";
        return false;
    }
    return true;
}

bool requestSystemShutdown(const AppContext& ctx, std::string& outError) {
    outError.clear();
    if (!ctx.spsmReady) {
        outError = "Servico spsm indisponivel para desligar o console.";
        return false;
    }
    const Result rc = spsmShutdown(false);
    if (R_FAILED(rc)) {
        logResult("power", "spsmShutdown(poweroff)", rc);
        outError = "Falha ao desligar (" + formatRcHex(rc) + ").";
        return false;
    }
    return true;
}

} // namespace sl
