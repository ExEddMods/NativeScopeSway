#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include <wincrypt.h>
#include <shlobj.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <atomic>
#include <cstddef>
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
using UInt32 = uint32_t;
using Address = uintptr_t;
using Byte = unsigned char;
constexpr UInt32 ae = 0x010B0F00;

struct Version {
    UInt32 version, plugin;
    char name[256], author[256];
    UInt32 independence, layout, runtimes[16], required, nonbreaking, breaking;
    Byte reserved[512];
};

static_assert(sizeof(Version) == 0x45c && offsetof(Version, runtimes) == 0x210);
extern "C" __declspec(dllexport) constinit const Version F4SEPlugin_Version{
    1, 0x01000000, "NativeScopeSway", "Native Scope Sway Project", 0, 4, {ae}, 0, 0, 0, {}};

struct Loader {
    UInt32 se, game, editor, isEditor;
    void *(*query)(UInt32);
    UInt32 (*handle)();
};

struct Msg {
    const char *sender;
    UInt32 type, size;
    void *data;
};

struct Bus {
    UInt32 version;
    bool (*listen)(UInt32, const char *, void (*)(Msg *));
};

namespace nss {
constexpr Byte overlayFlag = 0x04, steadyFlag = 0x08;
constexpr Address playerAimFlags = 0xe01;
Address game, mwb, tts;
using Update = void (*)(Byte *, float);
Update original;
wchar_t logname[MAX_PATH]{};

void log(const char *s) {
    if (!*logname)
        return;
    static std::atomic<unsigned> lines{};
    if (lines.load() >= 200 || lines.fetch_add(1) >= 200)
        return;
    FILE *f = nullptr;
    if (!_wfopen_s(&f, logname, L"a") && f) {
        fprintf(f, "%lu %s\n", GetTickCount(), s);
        fclose(f);
    }
}

template <class T> T read(Address a) {
    return *reinterpret_cast<volatile T *>(a);
}

#include "resolver.inc"
bool scopedInput();
#include "input.inc"

bool hashFile(Address module, char *out) {
    wchar_t path[MAX_PATH];
    auto len = GetModuleFileNameW((HMODULE)module, path, MAX_PATH);
    if (!len || len >= MAX_PATH)
        return false;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    HCRYPTPROV provider{};
    HCRYPTHASH hash{};
    bool ok = CryptAcquireContextW(&provider, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT) &&
              CryptCreateHash(provider, CALG_SHA_256, 0, 0, &hash);
    BYTE buf[16384];
    DWORD n;
    while (ok) {
        ok = ReadFile(file, buf, sizeof(buf), &n, nullptr) != 0;
        if (!ok || !n)
            break;
        ok = CryptHashData(hash, buf, n, 0) != 0;
    }
    BYTE sum[32];
    n = 32;
    ok = ok && CryptGetHashParam(hash, HP_HASHVAL, sum, &n, 0) && n == 32;
    if (hash)
        CryptDestroyHash(hash);
    if (provider)
        CryptReleaseContext(provider, 0);
    CloseHandle(file);
    if (!ok)
        return false;
    for (int i = 0; i < 32; i++)
        sprintf_s(out + 2 * i, 65 - 2 * i, "%02x", sum[i]);
    return true;
}

bool digest(Address module, const char *wanted) {
    char found[65]{}, msg[260];
    bool ok = hashFile(module, found) && !strcmp(found, wanted);
    sprintf_s(msg, "%s SHA256 expected=%s actual=%s",
              module == game  ? "Fallout4"
              : module == tts ? "TTS"
                              : "MWB",
              wanted, *found ? found : "unreadable");
    log(msg);
    return ok;
}

// Releasing Steady rearms the next press after AP exhaustion.
struct Gate {
    bool exhausted = false, wasDown = false, armed = false;

    bool hold(bool active, bool down, bool external, float ap) {
        if (!down) {
            exhausted = false;
            armed = false;
        }
        if (active && down && !wasDown && !external)
            armed = true;
        wasDown = down;
        if (!active || external)
            armed = false;
        if (!armed || !down || exhausted)
            return false;
        if (!(ap > 0.0f) || !std::isfinite(ap)) {
            exhausted = true;
            return false;
        }
        return true;
    }
};

Gate gate;
using Topic = void (*)(Byte *, UInt32, bool);
Topic dispatch;

struct BreathAudio {
    bool started = false;
    Address weapon = 0;

    void send(Byte *pc, bool inhale, bool depleted) {
        started = inhale;
        // Scope input stops dialogue non-forcibly. AP exhaustion goes straight to 6B.
        if (!depleted) {
            auto stop = (void (*)(Byte *, bool))read<Address>(read<Address>((Address)pc) + 0x308);
            stop(pc, false);
        }
        dispatch(pc, inhale ? 0x6a : 0x6b, false);
        static unsigned messages = 0;
        if (messages++ < 8)
            log(inhale ? "topic=6A press" : depleted ? "topic=6B exhausted" : "topic=6B release");
    }

    void observe(Byte *pc, bool press, bool steady, bool down, bool empty, Address current) {
        if (started && weapon != current) {
            started = false;
            return;
        }
        if (press && steady && !started) {
            weapon = current;
            send(pc, true, false);
        } else if (started && !steady) {
            if (!down || empty)
                send(pc, false, down && empty);
            else
                started = false;
        }
    }
};

BreathAudio audio;

enum Route { off, handled, overlay, gap, blocked };

Route route(bool visible, bool match, UInt32 state, Byte kind, Byte flags, bool other) {
    if (!visible || !match)
        return off;
    auto gun = (state >> 14) & 15;
    if (gun != 6 && gun != 8)
        return blocked;
    if (kind != 1 || other)
        return handled;
    if (flags & overlayFlag)
        return overlay;
    return gap;
}

bool scopedInput() {
    if (!tts)
        return false;
    Address pc = read<Address>(game + 0x32dd370);
    // MWB class 2 owns the breath action. Only filter after its handler has seen this press.
    if (mwb) {
        const auto kind = read<Byte>(mwb + compat.state + 16);
        if ((kind != 1 && kind != 2) || read<Byte>(mwb + compat.state + 17) != 1)
            return false;
    }
    return pc && route(read<Byte>(tts + lens.state + 0x51) == 1, read<Address>(tts + lens.state) != 0,
                       read<UInt32>(pc + 0x134), 1, read<Byte>(pc + playerAimFlags), false) == gap;
}

struct AP {
    void *owner;
    void *av;
    Address vt;

    float current() const {
        return ((float (*)(void *, void *))read<Address>(vt + 8))(owner, av);
    }

    void debit(float amount) const {
        ((void (*)(void *, UInt32, void *, float))read<Address>(vt + 0x30))(owner, 2, av, amount);
    }
};

using Cost = float (*)(Byte *, float);
using AvPtr = void *(*)();
Cost nativeCost;
AvPtr getAP;
std::atomic_flag updating = ATOMIC_FLAG_INIT;
std::atomic<bool> reset{true};

struct Scope {
    Byte *f;
    Byte own;

    Scope(Byte *ptr, Byte mask) : f(ptr), own(mask) {
        _InterlockedOr8((volatile char *)f, char(own));
    }

    ~Scope() {
        _InterlockedAnd8((volatile char *)f, char(~own));
    }
};

void update(Byte *pc, float deltaTime) {
    if (!pc)
        return;
    if (pc != read<Byte *>(game + 0x32dd370) || updating.test_and_set()) {
        original(pc, deltaTime);
        return;
    }

    struct Unlock {
        ~Unlock() {
            updating.clear();
        }
    } unlock;

    static Address previous = 0;
    if (reset.exchange(false)) {
        gate = {};
        audio = {};
        previous = 0;
    }
    const Address match = read<Address>(tts + lens.state);
    Byte kind = mwb ? read<Byte>(mwb + compat.state + 16) : 1;
    // A full release and the next device's press can precede the same graph update.
    if (!mwb && released.exchange(false))
        gate = {};
    bool down = mwb ? read<Byte>(mwb + compat.state + 17) == 1 : keys.load() != 0;
    Byte flags = pc[playerAimFlags];
    Route mode =
        route(read<Byte>(tts + lens.state + 0x51) == 1, match != 0, read<UInt32>((Address)pc + 0x134),
              kind, flags, mwb && read<Byte>(mwb + compat.state + 24) != 0);
    if (!mwb && mode == gap) {
        if (previous && previous != match) {
            gate.armed = false;
            audio = {};
        }
        previous = match;
    }
    static int last = -1;
    static unsigned entries = 0;
    bool steady = false;
    float before = -1, after = -1;
    if (mode != gap) {
        // Vanilla scope teardown clears steady state without a release topic.
        audio = {};
        if (!mwb)
            keys = 0;
        gate.hold(false, mwb && down, true, 0);
        original(pc, deltaTime);
    } else {
        const bool external = (flags & steadyFlag) != 0;
        AP ap{pc + 0x58, nullptr, read<Address>((Address)pc + 0x58)};
        if (down && !external) {
            ap.av = getAP();
            if (ap.av && ap.vt)
                before = ap.current();
        }
        const bool pressed = down && !gate.wasDown;
        steady = gate.hold(true, down, external, before);
        const Address weapon = mwb ? read<Address>(mwb + compat.state) : match;
        if (external)
            audio = {};
        else
            audio.observe(pc, pressed,
                          steady && std::isfinite(deltaTime) && deltaTime >= 0 && deltaTime <= 1, down,
                          gate.exhausted, weapon);
        if (steady) {
            if (!std::isfinite(deltaTime) || deltaTime < 0 || deltaTime > 1) {
                steady = false;
                gate.armed = false;
            } else if (deltaTime > 0) {
                float amount = nativeCost(pc, deltaTime);
                if (!std::isfinite(amount) || amount > 0) {
                    steady = false;
                    gate.armed = false;
                } else {
                    if (amount < 0)
                        ap.debit(amount);
                    after = ap.current();
                    if (!(after > 0)) {
                        gate.exhausted = true;
                        steady = false;
                    }
                }
            }
        }
        // A final charge can exhaust AP on the same tick as the press.
        if (audio.started && !steady)
            audio.observe(pc, false, false, down, gate.exhausted, weapon);
        // Limit the scope and steady flags to the engine graph update.
        Scope scoped(pc + playerAimFlags, Byte(overlayFlag | (steady ? steadyFlag : 0)));
        original(pc, deltaTime);
    }
    int event = int(mode) * 4 + int(steady) * 2 + int(down);
    if (last != event && entries < 32) {
        last = event;
        ++entries;
        char buf[220];
        const char *routes[] = {"inactive", "defer-owner", "native-overlay", "native-bridge",
                                "not-sighted"};
        sprintf_s(buf, "route=%s MWBclass=%u flags=%02x SteadyKey=%d breath=%d AP=%.3f->%.3f dt=%.6f",
                  routes[mode], mwb ? unsigned(kind) : 0u, unsigned(flags), int(down), int(steady),
                  before, after, deltaTime);
        log(buf);
    }
}

#include "validation.inc"

void message(Msg *m) {
    if (!m)
        return;
    if (m->type == 1 && !installed)
        install();
    if (installed && inputSafe && (m->type == 7 || m->type == 9 || m->type == 8 || m->type == 3)) {
        if (read<Address>(game + 0x256ce30) != (Address)update)
            log("Warning: animation slot changed after installation");
        attach(m->type);
    }
    if (m->type == 2 || m->type == 3 || m->type == 8) {
        observer.clear();
        reset = true;
    }
}
}

using namespace nss;

extern "C" __declspec(dllexport) bool F4SEPlugin_Load(const Loader *l) {
    if (!l || l->isEditor || l->game != ae || !l->query || !l->handle)
        return false;
    wchar_t base[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, 0, base)) && wcslen(base) < 210)
        swprintf_s(logname, L"%s\\My Games\\Fallout4\\F4SE\\NativeScopeSway.log", base);
    f4se = l->se;
    auto bus = (Bus *)l->query(1);
    return bus && bus->listen && bus->listen(l->handle(), "F4SE", message);
}
