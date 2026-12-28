#include <cassert>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static bool unsupported = false;

static HMODULE simulatedModule(LPCWSTR path) {
    if (unsupported && path &&
        (!lstrcmpiW(path, L"MWB.dll") || !lstrcmpiW(path, L"TrueThroughScope.dll")))
        return GetModuleHandleW(nullptr);
    return GetModuleHandleW(path);
}

#define GetModuleHandleW simulatedModule
#include "bridge.cpp"
#undef GetModuleHandleW
#include <vector>
#include <fstream>
#include <string>
static int calls = 0;
static Byte seen;

static void fakeUpdate(Byte *pc, float) {
    ++calls;
    seen = pc[0xe01];
}

// Local reference inputs arrive via a pipe. No game or framework bytes are shipped.
static Byte samples[34][12];

static void populate(Sig (&sites)[34]) {
    for (int i = 0; i < 34; i++)
        if (sites[i].mod)
            memcpy((void *)(sites[i].mod + sites[i].offset), samples[i], 12);
}

int main() {
    for (auto &row : samples)
        for (auto &b : row) {
            UInt32 x;
            assert(scanf_s("%2x", &x) == 1);
            b = Byte(x);
        }
    lens = {0x43fc0, 0x52bfe0};
    compat = {0x367390, 0x5c8368};
    assert(!F4SEPlugin_Load(nullptr));
    Loader bad{};
    assert(!F4SEPlugin_Load(&bad));
    for (UInt32 s = 0; s < 16; s++)
        for (Byte k = 0; k < 5; k++)
            for (int i = 0; i < 16; i++) {
                auto r = route(i & 1, i & 2, s << 14, k, (i & 4) ? 4 : 0, i & 8);
                assert((r == gap) == (i == 3 && k == 1 && (s == 6 || s == 8)));
            }
    for (int frames : {30, 60, 120, 240}) {
        Gate h;
        float ap = 50;
        for (int n = 0; n < frames * 2; n++) {
            assert(h.hold(true, true, false, ap));
            ap -= 10.0f / frames;
        }
        assert(fabsf(ap - 30) < .002f);
        assert(!h.hold(true, true, false, 0));
        assert(!h.hold(true, true, false, 20));
        assert(!h.hold(true, false, false, 20));
        assert(h.hold(true, true, false, 20));
        assert(!h.hold(false, true, false, 20));
        assert(!h.hold(true, true, false, 20));
        assert(!h.hold(true, false, false, 20));
        assert(!h.hold(true, true, true, 20));
    }
    std::vector<Byte> exe(0x3300000), a(0x600000), b(0x540000), actor(0x1000);
    game = (Address)exe.data();
    mwb = (Address)a.data();
    tts = (Address)b.data();
    original = &fakeUpdate;
    *reinterpret_cast<Address *>(game + 0x32dd370) = (Address)actor.data();
    a[0x5c8378] = 1;
    b[0x52c031] = 1;
    b[0x52bfe0] = 1;
    actor[0x135] = 0x80;
    actor[0x136] = 1;
    for (int j = 0; j < 256; j++) {
        actor[0xe01] = (Byte)j;
        update(actor.data(), .016f);
        assert(seen == (j | 4) && actor[0xe01] == j && calls == j + 1);
    }
    for (int i = 0; i < 4; i++) {
        actor[0xe01] = 0;
        a[0x5c8378] = Byte(i);
        update(actor.data(), .016f);
        assert(seen == (i == 1 ? 4 : 0));
    }
    b[0x52c031] = 0;
    a[0x5c8378] = 1;
    update(actor.data(), .016f);
    assert(!seen);
    assert(validate().fatal > 0);
    for (int with = 0; with < 2; with++) {
        mwb = with ? (Address)a.data() : 0;
        Sig fixture[] = {
#include "sites.inc"
        };
        populate(fixture);
        auto good = validate();
        assert(!good.fatal && !good.input && !good.advisory && good.checked == (with ? 34u : 31u));
        exe[0x1657de0] ^= 1;
        exe[0x1658240] ^= 1;
        exe[0xddd630] ^= 1;
        auto changed = validate();
        assert(!changed.fatal && changed.advisory == 2u && changed.input == 1u);
        exe[0xd61dd0] ^= 1;
        b[0x45743] ^= 1;
        assert(validate().fatal == 2);
    }
    puts(
        "PASS both runtime signature matrices, optional isolation, allocator changes and simultaneous failures");
    float initial = 10;
    static float apLeft = initial;
    static int charges = 0;
    static std::vector<UInt32> events;
    static Byte *target = actor.data();
    Address actorTable[0x62]{};
    actorTable[0x61] = (Address) + [](Byte *pc, bool force) {
        assert(pc == target && !force);
        events.push_back(0);
    };
    *reinterpret_cast<Address *>(target) = (Address)actorTable;
    dispatch = +[](Byte *pc, UInt32 id, bool force) {
        assert(pc == target && !force);
        events.push_back(id);
    };
    Address table[7]{};
    table[1] = (Address) + [](void *, void *) { return apLeft; };
    table[6] = (Address) + [](void *, UInt32 mode, void *av, float amount) {
        assert(mode == 2 && av == &apLeft);
        apLeft += amount;
        charges++;
    };
    getAP = +[]() -> void * { return &apLeft; };
    nativeCost = +[](Byte *, float deltaTime) { return -8 * deltaTime; };
    *reinterpret_cast<Address *>(actor.data() + 0x58) = (Address)table;
    b[0x52c031] = 1;
    a[0x5c8379] = 1;
    update(actor.data(), .25f);
    assert(seen == 12 && apLeft == 8 && charges == 1 && !actor[0xe01]);
    update(actor.data(), .25f);
    assert(seen == 12 && apLeft == 6 && charges == 2);
    update(actor.data(), .75f);
    assert(seen == 4 && apLeft == 0 && charges == 3);
    apLeft = initial;
    update(actor.data(), .1f);
    assert(seen == 4 && charges == 3);
    a[0x5c8379] = 0;
    update(actor.data(), .1f);
    a[0x5c8379] = 1;
    a[0x5c8380] = 1;
    update(actor.data(), .1f);
    assert(seen == 0 && charges == 3);
    a[0x5c8380] = 0;
    actor[0xe01] = 8;
    update(actor.data(), .1f);
    assert(seen == 12 && actor[0xe01] == 8 && charges == 3);
    puts("PASS AP dispatch, no duplicate owner, depletion and external flag preservation");
    assert(events == std::vector<UInt32>({0, 0x6a, 0x6b}));
    auto tick = [&](bool down, float deltaTime = .01f) {
        a[0x5c8379] = Byte(down);
        update(target, deltaTime);
    };
    actor[0xe01] = 0;
    tick(false);
    events.clear();
    for (int j = 0; j < 90; j++)
        tick(true);
    tick(false);
    tick(false);
    assert(events == std::vector<UInt32>({0, 0x6a, 0, 0x6b}));
    events.clear();
    apLeft = 0;
    tick(true);
    tick(false);
    assert(events.empty());
    apLeft = .001f;
    tick(true);
    tick(true);
    tick(false);
    assert(events == std::vector<UInt32>({0, 0x6a, 0x6b}));
    for (int scenario = 0; scenario < 5; scenario++) {
        events.clear();
        apLeft = 10;
        tick(true);
        if (scenario == 0)
            b[0x52c031] = 0;
        if (scenario == 1)
            a[0x5c8368]++;
        if (scenario == 2)
            a[0x5c8380] = 1;
        if (scenario == 3)
            a[0x5c8378] = 2;
        if (scenario == 4)
            actor[0xe01] = 4;
        tick(true);
        b[0x52c031] = 1;
        a[0x5c8380] = 0;
        a[0x5c8378] = 1;
        actor[0xe01] = 0;
        tick(true);
        tick(false);
        assert(events == std::vector<UInt32>({0, 0x6a}));
    }
    events.clear();
    tick(true);
    apLeft = 0;
    tick(true);
    tick(false);
    assert(events == std::vector<UInt32>({0, 0x6a, 0x6b}));
    puts(
        "PASS native topic order, sustained hold, release, exhaustion, dry press, ADS exit, switch and owner handoff");
    puts(
        "PASS route matrix 1280, hold/release and mock dt, 256 flag restores, exactly one dispatch, signature rejection");
#include "standalone.inc"
}
