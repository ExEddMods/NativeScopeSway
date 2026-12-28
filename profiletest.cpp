#include <cassert>
#include "bridge.cpp"
#include <string>

static void run(const wchar_t *dir, bool modern) {
    const auto &profile = modern ? behavior : optic;
    std::wstring path = std::wstring(dir) + (modern ? L"\\MWB.dll" : L"\\TrueThroughScope.dll");
    // Map only for inspection in this isolated test executable, no DLL entry point.
    HMODULE h = LoadLibraryExW(path.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
    assert(h);
    Address base = (Address)h;
    View orig{};
    Layout res{};
    wcscpy_s(logname, L"profiletest.log");
    assert(framework(base, modern, res));
    assert(imageView(base, orig));
    if (modern) {
        // Offline fixture for the reviewed MWB 3.3.0 image only. Runtime discovery uses ownership.
        mwb = base;
        Address table = base + 0x4f5528;
        assert(mwbHandler((Address)&table));
        assert(!mwbHandler((Address)&observer));
        mwb = 0;
    }
    auto id = *(const Version *)GetProcAddress(h, "F4SEPlugin_Version");
    auto load = (Address)GetProcAddress(h, "F4SEPlugin_Load");
    MODULEINFO info{};
    assert(K32GetModuleInformation(GetCurrentProcess(), h, &info, sizeof info));
    Address clone =
        (Address)VirtualAlloc(nullptr, info.SizeOfImage, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(clone);
    auto copy = [&](Span s) {
        Span x{clone + (s.base - base), s.size};
        memcpy((void *)x.base, (void *)s.base, s.size);
        return x;
    };
    View v{clone, copy(orig.code), copy(orig.data), copy(orig.constants)};
    load = clone + (load - base);
    Layout output{};
    auto resolveTest = [&] { return resolve(v, modern, &id, load, output); };
    assert(!resolveTest() && output.code == res.code && output.state == res.state);
    ++id.plugin;
    *(Byte *)(v.code.base + 8) ^= 1;
    *(Byte *)(clone + info.SizeOfImage - 1) ^= 1;
    assert(!resolveTest());
    assert(resolve(v, modern, nullptr, load, output) && resolve(v, modern, &id, 0, output));
    id.plugin ^= 0x1000000;
    assert(resolveTest());
    id.plugin ^= 0x1000000;
    Address start = clone + res.code;
    *(Byte *)(start + 3) ^= 1;
    assert(resolveTest());
    *(Byte *)(start + 3) ^= 1;
    memcpy((void *)(v.code.base + 64), (void *)(start + profile.anchor), 20);
    assert(resolveTest());
    memset((void *)(v.code.base + 64), 0, 20);
    auto moveField = [&](UInt32 i, int shift) {
        auto pos = (void *)(start + profile.refs[i].offset);
        int d;
        memcpy(&d, pos, 4);
        d += shift;
        memcpy(pos, &d, 4);
    };
    moveField(0, -128);
    assert(resolveTest());
    for (UInt32 i = 1; i < profile.count; i++)
        moveField(i, -128);
    assert(!resolveTest() && output.state == res.state - 128);
    auto save = v.data;
    v.data.size = 8;
    assert(resolveTest());
    v.data = save;
    auto literal = relative(start + (modern ? 0x40 : 0x17b6));
    *(Byte *)literal ^= 1;
    assert(resolveTest());
    *(Byte *)literal ^= 1;
    // Move the code region and associated literal by 256 bytes. Compensate RIP references.
    for (UInt32 i = 0; i < profile.count; i++)
        moveField(i, -256);
    memmove((void *)(start + 256), (void *)start, profile.length);
    memset((void *)start, 0, 256);
    memcpy((void *)(literal + 256), (void *)literal, modern ? 7 : 30);
    assert(!resolveTest() && output.code == res.code + 256 && output.state == res.state - 128);
    game = 0;
    mwb = modern ? clone : 0;
    tts = modern ? 0 : clone;
    if (modern)
        compat = output;
    else
        lens = output;
    auto status = validate();
    assert(!status.fatal && status.checked == (modern ? 3u : 2u));
    auto fieldSite = clone + output.code + (modern ? 0x99u : 0x1783u);
    *(Byte *)fieldSite ^= 1;
    assert(validate().fatal == 1);
    *(Byte *)fieldSite ^= 1;
    DWORD old;
    auto field = (void *)(clone + output.state);
    assert(VirtualProtect(field, 120, PAGE_READONLY, &old));
    assert(resolveTest());
    VirtualFree((void *)clone, 0, MEM_RELEASE);
    FreeLibrary(h);
    printf(
        "PASS %s mapped baseline, patch version, unrelated changes, moved code and state, ambiguous, layout, ABI, permissions, semantic and code rejection\n",
        modern ? "MWB" : "TTS");
}

int wmain(int argc, wchar_t **argv) {
    assert(argc == 2);
    run(argv[1], false);
    run(argv[1], true);
}
