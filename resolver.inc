struct Reference {
    UInt32 offset, tail, field;
};

struct Profile {
    UInt32 length, anchor;
    Byte first;
    UInt32 tag;
    const char *key;
    const char *hash;
    Reference refs[48];
    UInt32 count;
};

#include "TrueThroughScope.inc"
#include "MWB.inc"

struct Layout {
    UInt32 code, state;
};

Layout lens{}, compat{};

struct Span {
    Address base{};
    size_t size{};

    bool contains(Address p, size_t n) const {
        return p >= base && n <= size && p - base <= size - n;
    }
};

struct View {
    Address module;
    Span code, data, constants;
};

bool pages(Address module, Address ptr, size_t bytes, bool executable = false, bool writable = false) {
    if (!ptr || bytes > UINTPTR_MAX - ptr)
        return false;
    Address end = ptr + bytes;
    while (ptr < end) {
        MEMORY_BASIC_INFORMATION m{};
        if (!VirtualQuery((void *)ptr, &m, sizeof m) || m.State != MEM_COMMIT ||
            (Address)m.AllocationBase != module || (m.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
            return false;
        DWORD access = m.Protect & 255;
        if (executable) {
            if (access != PAGE_EXECUTE_READ && access != PAGE_EXECUTE_WRITECOPY &&
                access != PAGE_EXECUTE_READWRITE)
                return false;
        } else if (access != PAGE_READWRITE && access != PAGE_WRITECOPY &&
                   (writable || access != PAGE_READONLY))
            return false;
        ptr = (Address)m.BaseAddress + m.RegionSize;
    }
    return true;
}

const char *filenameOnly(const char *s) {
    const char *last = strrchr(s, '\\');
    return last ? last + 1 : s;
}

bool imageView(Address base, View &v) {
    MODULEINFO info{};
    if (!K32GetModuleInformation(GetCurrentProcess(), (HMODULE)base, &info, sizeof info) ||
        info.SizeOfImage > 256 * 1024 * 1024)
        return false;
    Span module{base, info.SizeOfImage};
    if (!pages(base, base, sizeof(IMAGE_DOS_HEADER)))
        return false;
    auto dos = (const IMAGE_DOS_HEADER *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0)
        return false;
    Address nt = base + dos->e_lfanew;
    if (!module.contains(nt, sizeof(IMAGE_NT_HEADERS64)) || !pages(base, nt, sizeof(IMAGE_NT_HEADERS64)))
        return false;
    auto pe = (const IMAGE_NT_HEADERS64 *)nt;
    if (pe->Signature != IMAGE_NT_SIGNATURE || pe->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        pe->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        pe->FileHeader.SizeOfOptionalHeader != sizeof(IMAGE_OPTIONAL_HEADER64))
        return false;
    auto sections = IMAGE_FIRST_SECTION(pe);
    size_t n = pe->FileHeader.NumberOfSections;
    if (n > 96 || !module.contains((Address)sections, n * sizeof(*sections)) ||
        !pages(base, (Address)sections, n * sizeof(*sections)))
        return false;
    v = {base, {}, {}, {}};
    for (size_t i = 0; i < n; i++) {
        auto &s = sections[i];
        auto name = (const char *)s.Name;
        Span *span = !strncmp(name, ".text", 8)    ? &v.code
                     : !strncmp(name, ".data", 8)  ? &v.data
                     : !strncmp(name, ".rdata", 8) ? &v.constants
                                                   : nullptr;
        if (!span)
            continue;
        if (span->base || !s.Misc.VirtualSize ||
            !module.contains(base + s.VirtualAddress, s.Misc.VirtualSize))
            return false;
        if (bool(s.Characteristics & IMAGE_SCN_MEM_EXECUTE) != (span == &v.code) ||
            bool(s.Characteristics & IMAGE_SCN_MEM_WRITE) != (span == &v.data))
            return false;
        *span = {base + s.VirtualAddress, s.Misc.VirtualSize};
    }
    return v.data.base && v.constants.base && v.code.base && pages(base, v.code.base, v.code.size, true);
}

bool fingerprint(Byte *data, UInt32 size, const char *want) {
    HCRYPTPROV p{};
    HCRYPTHASH h{};
    Byte sum[32];
    DWORD n = 32;
    bool ok = CryptAcquireContextW(&p, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT) &&
              CryptCreateHash(p, CALG_SHA_256, 0, 0, &h) && CryptHashData(h, data, size, 0) &&
              CryptGetHashParam(h, HP_HASHVAL, sum, &n, 0) && n == 32;
    if (h)
        CryptDestroyHash(h);
    if (p)
        CryptReleaseContext(p, 0);
    if (!ok)
        return false;
    char hex[65];
    for (int i = 0; i < 32; i++)
        sprintf_s(hex + i * 2, 65 - 2 * i, "%02x", sum[i]);
    return !strcmp(hex, want);
}

Address relative(Address displacement, UInt32 tail = 0) {
    int32_t delta;
    memcpy(&delta, (void *)displacement, 4);
    return displacement + 4 + tail + delta;
}

const char *resolve(const View &v, bool isMWB, const Version *identity, Address load, Layout &result) {
    const auto &profile = isMWB ? behavior : optic;
    if (!identity || !v.code.contains(load, 1) || identity->version != 1 ||
        strncmp(identity->name, isMWB ? "Modern Weapon Behavior" : "TrueThroughScope", 256))
        return "missing or incompatible F4SE interface";
    if (!identity->plugin || (identity->plugin >> 24) != (isMWB ? 3u : 0u))
        return "unreviewed major version";
    Address hit = 0;
    for (Address pos = v.code.base; v.code.contains(pos, 20);) {
        auto found = (Address)memchr((void *)pos, profile.first, v.code.size - (pos - v.code.base) - 19);
        if (!found)
            break;
        UInt32 tag = 2166136261u;
        for (UInt32 i = 0; i < 20; i++)
            tag = (tag ^ ((Byte *)found)[i]) * 16777619u;
        if (tag == profile.tag && fingerprint((Byte *)found, 20, profile.key)) {
            if (hit)
                return "ambiguous code anchor";
            hit = found;
        }
        pos = found + 1;
    }
    if (!hit || !v.code.contains(hit - profile.anchor, profile.length))
        return "missing or truncated code region";
    Address start = hit - profile.anchor;
    Byte normalized[13000];
    memcpy(normalized, (void *)start, profile.length);
    Address state = 0;
    for (UInt32 i = 0; i < profile.count; i++) {
        auto r = profile.refs[i];
        Address field = relative(start + r.offset, r.tail);
        if (!i)
            state = field - r.field;
        if (field != state + r.field)
            return "inconsistent state layout or cross-reference";
        memset(normalized + r.offset, 0, 4);
    }
    if ((state & 7) || !v.data.contains(state, isMWB ? 32 : 120))
        return "state outside aligned writable section";
    if (!fingerprint(normalized, profile.length, profile.hash))
        return "changed code or interface operations";
    size_t length = isMWB ? 7 : 30;
    auto literal = isMWB ? "28887096816ebdcfe8728d01a171b9af26e66e65535f2041c5aa5ef5b63ef7ab"
                         : "f50cd2acf319e3ae8d461dacfebb1f44e244c859d51ebe7961e0343c53e22aa3";
    Address text = relative(start + (isMWB ? 0x3673d0 - 0x367390 : 0x45776 - 0x43fc0));
    if (!v.constants.contains(text, length) || !pages(v.module, text, length) ||
        !fingerprint((Byte *)text, UInt32(length), literal))
        return "action or ADS semantic marker mismatch";
    if (!pages(v.module, state, isMWB ? 32 : 120, false, true))
        return "state page ownership or permissions";
    result = {UInt32(start - v.module), UInt32(state - v.module)};
    return nullptr;
}

bool framework(Address base, bool isMWB, Layout &result) {
    View v{};
    char line[300];
    auto module = (HMODULE)base;
    auto ver = (const Version *)GetProcAddress(module, "F4SEPlugin_Version");
    auto load = (Address)GetProcAddress(module, "F4SEPlugin_Load");
    auto tag = isMWB ? "MWB3-ownership" : "TTS0-optic";
    const char *err = "invalid x64 image, sections or version export";
    if (imageView(base, v) && pages(base, (Address)ver, 264))
        err = resolve(v, isMWB, ver, load, result);
    if (err)
        sprintf_s(line, "%s rejected: %s", tag, err);
    else
        sprintf_s(
            line,
            "%s accepted: x64 exports OK, unique code +%X, SHA256 normalized OK, literal OK, %u RIP references agree, state +%X RW",
            tag, result.code, isMWB ? behavior.count : optic.count, result.state);
    log(line);
    return !err;
}
