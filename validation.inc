struct Results {
    unsigned fatal{}, input{}, advisory{}, checked{};
};

struct Sig {
    Address mod, offset;
    const char *digest;
};

Results validate() {
    Sig list[] = {
#include "sites.inc"
    };
    Results result;
    for (auto &s : list) {
        if (!s.mod)
            continue;
        Address originalSite = s.offset;
        int field = -1;
        Layout layout{};
        bool modern = s.mod == mwb;
        // Normalize RIP displacements only after checking their live targets.
        if (s.mod == tts || s.mod == mwb) {
            layout = modern ? compat : lens;
            UInt32 relativeSite = UInt32(s.offset) - (modern ? 0x367390u : 0x43fc0u);
            s.offset = layout.code + relativeSite;
            if (!modern || relativeSite != 0x368120 - 0x367390) {
                field = modern ? (relativeSite == 0x367429 - 0x367390 ? 17 : 16) : 0x51;
            }
        }
        auto at = (char *)(s.mod + s.offset);
        bool unused =
            s.mod == game && (s.offset == 0x1659400 || s.offset == 0x16596d0 || s.offset == 0x1657de0 ||
                              s.offset == 0x1658240 || s.offset == 0xddbe50 || s.offset == 0xddbff0);
        bool auxiliary =
            s.mod == game && (s.offset == 0xddc350 || s.offset == 0xddc461 || s.offset == 0x167c1e0 ||
                              s.offset == 0xddd630 || s.offset == 0xddd6a6 || s.offset == 0xddd6d3 ||
                              s.offset == 0xddd6e6 || s.offset == 0xddc3e0 || s.offset == 0xddc409 ||
                              s.offset == 0xddc541 || s.offset == 0xddc056 || s.offset == 0x1659480 ||
                              s.offset == 0x16596e0);
        Byte sample[12]{};
        SIZE_T count = 0;
        bool readable = ReadProcessMemory(GetCurrentProcess(), at, sample, sizeof sample, &count) &&
                        count == sizeof sample;
        bool same = true;
        if (field >= 0) {
            int displacement;
            memcpy(&displacement, sample + 3, 4);
            same = s.offset + 7 + displacement == layout.state + field;
            int canonical = int((modern ? 0x5c8368u : 0x52bfe0u) + field - originalSite - 7);
            memcpy(sample + 3, &canonical, 4);
        }
        same = readable && same && fingerprint(sample, 12, s.digest);
        ++result.checked;
        char msg[480];
        const char *image = s.mod == game ? "Fallout4" : s.mod == tts ? "TTS" : "MWB";
        if (!same) {
            if (unused)
                ++result.advisory;
            else if (auxiliary)
                ++result.input;
            else
                ++result.fatal;
        }
        sprintf_s(msg, "signature #%02u %s+%llX %s %s", unsigned(&s - list + 1), image, s.offset,
                  unused      ? "unused legacy site"
                  : auxiliary ? "observer"
                              : "required",
                  same ? "OK" : "MISMATCH");
        if (!same)
            log(msg);
        if (!same && readable && sample[0] == 0xe9 && field < 0) {
            int disp;
            memcpy(&disp, sample + 1, 4);
            Address target = (Address)at + 5 + disp;
            HMODULE owner = nullptr;
            char path[MAX_PATH]{};
            if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                       GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   (LPCSTR)target, &owner))
                GetModuleFileNameA(owner, path, MAX_PATH);
            sprintf_s(msg, "Direct jump target=%p owner=%.255s", (void *)target,
                      owner ? filenameOnly(path) : "private/unknown");
            log(msg);
        }
    }
    return result;
}

UInt32 f4se{};

void moduleInfo(Address base, const char *label) {
    if (!base) {
        char msg[100];
        sprintf_s(msg, "%s absent", label);
        log(msg);
        return;
    }
    auto ver = (const Version *)GetProcAddress((HMODULE)base, "F4SEPlugin_Version");
    if (!pages(base, (Address)ver, 264))
        ver = nullptr;
    char msg[180];
    sprintf_s(msg, "%s base=%p F4SEPlugin_Version=%08X (0 if unavailable)", label, (void *)base,
              ver ? ver->plugin : 0);
    log(msg);
}

void activate();

void install() {
    game = (Address)GetModuleHandleW(nullptr);
    mwb = (Address)GetModuleHandleW(L"MWB.dll");
    tts = (Address)GetModuleHandleW(L"TrueThroughScope.dll");
    char msg[300];
    sprintf_s(
        msg,
        "Native Scope Sway 1.0.0 RC3 build AE240-RC3 stage=1 PostPostLoad runtime=%08X F4SE=%08X mode=%s",
        ae, f4se, mwb ? "MWB" : "standalone");
    log(msg);
    moduleInfo(tts, "TrueThroughScope");
    moduleInfo(mwb, "MWB");
    bool allowed = uniqueModules();
    if (!allowed)
        log("Inactive: duplicate, legacy, ambiguous MWB module or enumeration failure");
    bool gameOK = digest(game, "fdcef37ac1230af6d0b0050eb2142b139ef3a867b37b9211fb6edfcc646072f8");
    bool ttsOK = tts && framework(tts, false, lens);
    bool mwbOK = !mwb || framework(mwb, true, compat);
    if (!ttsOK)
        log("TTS missing or unsupported");
    if (!mwbOK)
        log("unsupported MWB profile, native fallback suppressed");
    if (!gameOK || !ttsOK || !mwbOK || !allowed) {
        log("Final: inactive before RVA access");
        return;
    }
    log(mwb ? "AE240 engine hash OK / TTS + MWB profiles verified"
            : "AE240 engine hash OK / TTS profile verified / MWB absent");
    activate();
}

void activate() {
    char msg[340];
    auto result = validate();
    sprintf_s(msg, "Checked %u runtime sites including relocated framework references", result.checked);
    log(msg);
    diagnose(1);
    auto slot = (void **)(game + 0x256ce30);
    original = (Update)(game + 0xd61dd0);
    HMODULE owner = nullptr;
    char path[MAX_PATH]{};
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)*slot, &owner))
        GetModuleFileNameA(owner, path, MAX_PATH);
    sprintf_s(
        msg,
        "Animation +256CE30 expected=%p actual=%p owner=%.155s requiredFailures=%u inputFailures=%u advisory=%u",
        (void *)original, *slot, owner ? filenameOnly(path) : "unknown", result.fatal, result.input,
        result.advisory);
    log(msg);
    if (result.fatal || *slot != (void *)original) {
        log("Final: inactive, required signature failure or occupied animation slot");
        return;
    }
    inputSafe = !result.input;
    nativeCost = (Cost)(game + 0x6cd6d0);
    dispatch = (Topic)(game + 0xc7f010);
    getAP = (AvPtr)(game + 0xcca350);
    if (!claim(slot, (void *)original, (void *)update)) {
        log("Final: inactive, animation claim failed");
        return;
    }
    installed = true;
    log(mwb && !inputSafe ? "MWB bridge active, melee filter disabled by input validation"
        : mwb             ? "MWB bridge active, melee filter pending"
        : inputSafe       ? "Animation installed, waiting for InputLoaded"
                          : "Final: degraded sway only, observer signature failure");
}
