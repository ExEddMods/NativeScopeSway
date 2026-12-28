std::atomic<UInt32> keys{};
std::atomic<bool> released{};

void clearButtons(UInt32 mask) {
    const UInt32 before = keys.fetch_and(~mask);
    if (before && !(before & ~mask))
        released = true;
}

Address steadyName{}, meleeName{};
bool filterReady = false;

struct Array {
    Address data;
    UInt32 capacity, pad, count, pad2;
};

static_assert(sizeof(Array) == 24);

UInt32 mapped(UInt32 device, Address action = steadyName, UInt32 contextId = 0x11) {
    if (device >= 3 || !action)
        return ~0u;
    Address manager = read<Address>(game + 0x31f0b88);
    if (!manager)
        return ~0u;
    Address context = read<Address>(manager + 8 + contextId * 8);
    if (!context)
        return ~0u;
    Address a = context + device * 24, data = read<Address>(a);
    UInt32 count = read<UInt32>(a + 16);
    if (!data || count > read<UInt32>(a + 8) || count > 4096)
        return ~0u;
    for (UInt32 i = 0; i < count; i++) {
        Address row = data + i * 24;
        if (read<Address>(row) == action)
            return read<UInt32>(row + 8);
    }
    return ~0u;
}

void showMapping() {
    char s[160];
    sprintf_s(
        s,
        "Steady live scope context keyboard=%X mouse=%X controller=%X (FF unbound, FFFFFFFF unavailable)",
        mapped(0), mapped(1), mapped(2));
    log(s);
}

// The virtual order and padding match AE PlayerInputHandler, including unused callbacks.
struct Observer {
    bool enabled = true;
    Byte padding[39]{};
    virtual ~Observer() = default;

    virtual bool accept(Byte *e) {
        return e && read<UInt32>((Address)e + 16) == 0;
    }

    virtual void kinect(Byte *) {}

    virtual void connect(Byte *) {}

    virtual void stick(Byte *) {}

    virtual void cursor(Byte *) {}

    virtual void mouse(Byte *) {}

    virtual void character(Byte *) {}

    virtual void button(Byte *event) {
        const Address b = (Address)event;
        const UInt32 dev = read<UInt32>(b + 8);
        if ((mwb && !filterReady) || dev >= 3 || read<UInt32>(b + 0x24) == 2)
            return;
        const UInt32 id = read<UInt32>(b + 0x30);
        const bool down = read<float>(b + 0x38) > 0;
        const bool press = down && read<float>(b + 0x3c) == 0;
        auto &key = held[dev];
        const UInt32 mask = 1u << dev;
        if (press) {
            const UInt32 binding = mapped(dev);
            if (id != binding || binding == 0xff || binding == ~0u ||
                (mwb && mapped(dev, meleeName, 0) != id) || !scopedInput()) {
                if (key.id == id)
                    release(dev);
                return;
            }
            key = {id, 0};
            if (!mwb)
                keys.fetch_or(mask);
            if (reports < 12) {
                ++reports;
                char line[96];
                sprintf_s(line, "Scoped Steady press device=%u code=%X", dev, id);
                log(line);
            }
        }
        if (id != key.id || id == ~0u)
            return;
        // AE stops dispatch at handled = 2. Pair the release even if ADS or the map changed.
        *reinterpret_cast<UInt32 *>(event + 0x24) = 2;
        if (!down) {
            if (mwb && reports < 12)
                log("MWB shared Steady release consumed");
            release(dev);
        } else {
            key.missed = 0;
            if (!mwb && !press && (mapped(dev) != id || !scopedInput()))
                clearButtons(mask);
        }
    }

    virtual void finish() {
        if (mwb)
            return;
        // Button events repeat while held. Retire lost releases by input batch, never render frame.
        for (UInt32 dev = 0; dev < 3; ++dev)
            if (held[dev].id != ~0u && held[dev].missed < 3 && ++held[dev].missed == 3)
                clearButtons(1u << dev);
    }

    void clear() {
        for (UInt32 dev = 0; dev < 3; ++dev)
            release(dev);
    }

  private:
    struct Button {
        UInt32 id = ~0u;
        UInt32 missed = 0;
    };

    static inline UInt32 reports{};
    static Button held[3];

    static void release(UInt32 dev) {
        held[dev] = {};
        if (!mwb)
            clearButtons(1u << dev);
    }

    virtual void extra(Byte *) {}
};

static_assert(sizeof(Observer) == 0x30);
Observer::Button Observer::held[3]{};
Observer observer;
bool inputSafe = false;
using AddHandler = void (*)(Address, Observer *, bool);

bool mwbHandler(Address handler) {
    if (!handler)
        return false;
    const Address table = read<Address>(handler);
    return pages(mwb, table, 9 * sizeof(Address)) && pages(mwb, read<Address>(table + 0x40), 1, true);
}

// Preserve every other handler's order. MWB must see the unmodified event first.
bool prioritize(Array &list, bool (*owns)(Address) = mwbHandler) {
    if (!list.data || list.capacity > 4096 || list.count > list.capacity)
        return false;
    auto handlers = reinterpret_cast<Address *>(list.data);
    UInt32 target = 0, index = list.count;
    for (UInt32 i = 0; i < list.count; ++i) {
        if (handlers[i] == (Address)&observer)
            index = i;
        else if (mwb && owns(handlers[i])) {
            if (target)
                return false;
            target = i + 1;
        }
    }
    if (index == list.count || (mwb && !target) || target > index)
        return false;
    if (index != target) {
        memmove(handlers + target + 1, handlers + target, (index - target) * sizeof(Address));
        handlers[target] = (Address)&observer;
    }
    return true;
}

bool ensureObserver(Address pc, AddHandler add) {
    auto &list = *(Array *)(pc + 0x90);
    for (int pass = 0; pass < 2; pass++) {
        if (!list.data || !list.count || list.capacity > 4096 || list.count > list.capacity) {
            log("Invalid or empty player handler list");
            return false;
        }
        for (UInt32 i = 0; i < list.count; i++)
            if (read<Address>(list.data + 8 * i) == (Address)&observer)
                return true;
        if (!pass)
            add(pc, &observer, false);
    }
    return false;
}

void describe(UInt32 stage, Address slot) {
    Address actual = read<Address>(slot);
    HMODULE owner = nullptr;
    char path[MAX_PATH]{}, line[600];
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)actual, &owner))
        GetModuleFileNameA(owner, path, MAX_PATH);
    sprintf_s(
        line,
        "F4SE stage=%u receiver=%s slot=%p expected=%p actual=%p module=%.255s offset=%llX %s (read only)",
        stage, slot == game + 0x2571a30 ? "Fallout4+2571A30" : "instance", (void *)slot,
        (void *)(game + 0xddbe50), (void *)actual, owner ? filenameOnly(path) : "unknown",
        actual - (Address)owner, actual == game + 0xddbe50 ? "vanilla" : "target differs");
    log(line);
}

void diagnose(UInt32 stage) {
    describe(stage, game + 0x2571a30);
    Address pc = read<Address>(game + 0x31f0b80);
    if (pc) {
        Address vt = read<Address>(pc);
        if (vt && vt != game + 0x2571a30)
            describe(stage, vt);
    }
}

bool installed = false, registered = false;

void attach(UInt32 stage) {
    diagnose(stage);
    Address pc = read<Address>(game + 0x31f0b80);
    if (!pc) {
        log("Degraded: PlayerControls unavailable, sway only");
        return;
    }
    if (!steadyName)
        ((void (*)(Address *, const char *))(game + 0x167c1e0))(&steadyName,
                                                                (const char *)(game + 0x253ecd0));
    if (mwb && !meleeName)
        ((void (*)(Address *, const char *))(game + 0x167c1e0))(&meleeName, "Melee");
    if (!steadyName || (mwb && !meleeName)) {
        log("Input filter unavailable: missing action identifier");
        return;
    }
    showMapping();
    registered = ensureObserver(pc, (AddHandler)(game + 0xddd630));
    if (registered && (mwb || read<Address>(read<Address>(pc + 0x90)) != (Address)&observer)) {
        // Same write lock as PlayerControls::AddHandler. Never hold it across registration.
        using Lock = void (*)(Address);
        const Address lock = game + 0x330cce8;
        reinterpret_cast<Lock>(game + 0x1659480)(lock);
        registered = prioritize(*reinterpret_cast<Array *>(pc + 0x90));
        reinterpret_cast<Lock>(game + 0x16596e0)(lock);
    }
    if (mwb) {
        filterReady = registered;
        log(registered ? "MWB melee filter ready after MWB input handler"
                       : "MWB melee filter inactive: cannot verify handler order");
        return;
    }
    log(registered ? "Native observer registered and verified"
                   : "Degraded: observer missing, sway only");
    if (registered)
        log((mapped(0) & mapped(1) & mapped(2)) == ~0u
                ? "Final: awaiting scope mappings"
                : "Final: native bridge ready, button delivery pending");
}

bool claim(void **slot, void *expected, void *replacement) {
    DWORD old = 0, tmp;
    if (!VirtualProtect(slot, sizeof(void *), PAGE_READWRITE, &old)) {
        log("VirtualProtect failed");
        return false;
    }
    auto was = InterlockedCompareExchangePointer(slot, replacement, expected);
    if (!VirtualProtect(slot, sizeof(void *), old, &tmp))
        log("Warning: protection restore failed");
    if (was != expected)
        log("Slot owner changed during installation");
    return was == expected;
}

bool uniqueModules() {
    HMODULE modules[2048];
    DWORD bytes = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), modules, sizeof modules, &bytes) ||
        bytes > sizeof modules)
        return false;
    int copies = 0;
    for (size_t i = 0; i < bytes / sizeof(HMODULE); i++) {
        auto ver = (const Version *)GetProcAddress(modules[i], "F4SEPlugin_Version");
        if (!ver)
            continue;
        if (!pages((Address)modules[i], (Address)ver, 264))
            return false;
        if (!strncmp(ver->name, "TFTrueScopeStability", 256))
            return false;
        if (!strncmp(ver->name, "NativeScopeSway", 256))
            copies++;
        if (!strncmp(ver->name, "TrueThroughScope", 256) && (Address)modules[i] != tts)
            return false;
        if (!strncmp(ver->name, "Modern Weapon Behavior", 256) && (Address)modules[i] != mwb)
            return false;
    }
    return copies == 1 && !GetModuleHandleW(L"TFTrueScopeStability.dll");
}
