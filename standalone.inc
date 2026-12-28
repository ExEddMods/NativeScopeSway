mwb = 0;
events.clear();
apLeft = 8;
charges = 0;
reset = true;
alignas(8) Byte button[64]{};
auto addr = (Address)button;
*reinterpret_cast<Address *>(addr) = game + 0x2538af8;
Address manager[35]{};
*reinterpret_cast<Address *>(game + 0x31f0b88) = (Address)manager;
Array maps[3]{};
manager[18] = (Address)maps;
UInt32 mapping[3] = {0xa4, 3, 64};
steadyName = 77;
Address rows[3][3]{};
for (UInt32 i = 0; i < 3; i++) {
    rows[i][0] = steadyName;
    rows[i][1] = mapping[i];
    maps[i] = {(Address)rows[i], 1, 0, 1, 0};
}
alignas(8) Byte controls[0xc0]{};
Address handlers[3] = {123};
auto &list = *(Array *)(controls + 0x90);
list = {(Address)handlers, 3, 0, 1, 0};
auto add = +[](Address pc, Observer *h, bool subset) {
    assert(!subset);
    auto &arr = *(Array *)(pc + 0x90);
    ((Address *)arr.data)[arr.count++] = (Address)h;
};
assert(!ensureObserver((Address)controls, +[](Address, Observer *, bool) {}));
assert(ensureObserver((Address)controls, add) && ensureObserver((Address)controls, add) &&
       list.count == 2 && handlers[0] == 123);
auto handler = (Observer *)handlers[1];
auto emit = [&](UInt32 dev, UInt32 id, float v, float time = 0) {
    *reinterpret_cast<UInt32 *>(addr + 8) = dev;
    *reinterpret_cast<UInt32 *>(addr + 0x30) = id;
    *reinterpret_cast<float *>(addr + 0x38) = v;
    *reinterpret_cast<float *>(addr + 0x3c) = time;
    *reinterpret_cast<UInt32 *>(addr + 0x24) = 0;
    auto vt = *(Address **)handler;
    assert(*((Byte *)handler + 8));
    if (((bool (*)(Observer *, Byte *))vt[1])(handler, button))
        ((void (*)(Observer *, Byte *))vt[8])(handler, button);
};
auto key = [&](UInt32 dev, UInt32 id, float v, float time = 0) {
    emit(dev, id, v, time);
    handler->finish();
    update(target, .125f);
};
for (UInt32 i = 0; i < 3; i++) {
    events.clear();
    apLeft = 8;
    charges = 0;
    key(i, 100, 1);
    assert(seen == 4);
    key(i, mapping[i], 1);
    assert(seen == 12 && charges == 1 && apLeft == 7);
    key(i, mapping[i], 1, 1);
    assert(charges == 2 && apLeft == 6);
    key(i, mapping[i], 0);
    assert(seen == 4 && charges == 2);
    assert(events == std::vector<UInt32>({0, 0x6a, 0, 0x6b}));
}
events.clear();
charges = 0;
apLeft = 1;
key(2, 64, 1);
apLeft = 8;
key(2, 64, 1, 1);
key(2, 64, 0);
assert(charges == 1 && events == std::vector<UInt32>({0, 0x6a, 0x6b}));
key(2, 64, 1);
b[0x52bfe0] = 2;
key(2, 64, 1, 1);
assert(seen == 4 && charges == 2);
Msg load{"F4SE", 2, 0, nullptr};
message(&load);
assert(!keys && reset);
key(2, 64, 1, 1);
assert(charges == 2);
actor[0xe01] = 4;
key(2, 64, 1);
assert(seen == 4 && charges == 2);
actor[0xe01] = 0;
b[0x52c031] = 0;
key(2, 64, 0);
assert(!seen);
puts("PASS standalone input observation, device mappings, AP, audio, owner, ADS, optic and reset");
assert(prioritize(list) && prioritize(list) && handlers[0] == (Address)handler && handlers[1] == 123);
b[0x52c031] = 1;
auto consumed = [&] { return read<UInt32>(addr + 0x24) == 2; };
emit(0, 99, 1);
assert(!consumed() && !keys);
*reinterpret_cast<UInt32 *>(addr + 0x30) = mapping[0];
*reinterpret_cast<UInt32 *>(addr + 0x24) = 2;
handler->button(button);
assert(!keys);
apLeft = 1;
key(0, mapping[0], 1);
assert(gate.exhausted);
apLeft = 10;
emit(0, mapping[0], 0);
key(2, mapping[2], 1);
assert(!gate.exhausted && seen == 12);
emit(1, mapping[1], 1);
emit(2, mapping[2], 0);
key(1, mapping[1], 1, .1f);
assert(keys == 2 && seen == 12);
rows[1][1] = 6;
key(1, mapping[1], 1, .2f);
assert(!keys && consumed());
key(1, mapping[1], 0);
rows[1][1] = mapping[1];
actor[0xe01] = 4;
key(0, mapping[0], 1);
assert(!consumed() && !keys);
actor[0xe01] = 0;
puts("PASS same-batch exhaustion recovery, mixed mouse input, remap while held and native overlay");
for (int i = 0; i < 6; ++i) {
    apLeft = 20;
    UInt32 first = (i % 2) ? 0 : 2, next = 2 - first;
    key(first, mapping[first], 1);
    assert(consumed() && seen == 12);
    key(next, mapping[next], 1);
    assert(consumed() && seen == 12);
    key(first, mapping[first], 0);
    assert(consumed() && seen == 12);
    key(next, mapping[next], 0);
    assert(consumed() && !keys && seen == 4);
}
key(0, mapping[0], 1);
handler->finish();
handler->finish();
update(target, .125f);
assert(!keys && seen == 4);
key(2, mapping[2], 1);
assert(seen == 12);
b[0x52c031] = 0;
key(2, mapping[2], 0);
assert(consumed() && !keys);
key(0, mapping[0], 1);
assert(!consumed() && !keys);
key(0, mapping[0], 0);
b[0x52c031] = 1;
mwb = (Address)a.data();
Address chain[] = {111, 222, (Address)handler};
Array ordered{(Address)chain, 3, 0, 3, 0};
assert(!prioritize(ordered, +[](Address) { return false; }));
assert(!prioritize(ordered, +[](Address) { return true; }));
assert(prioritize(ordered, +[](Address entry) { return entry == 111; }));
assert(chain[0] == 111 && chain[1] == (Address)handler && chain[2] == 222);
filterReady = true;
meleeName = 78;
Array gameplay[3]{};
manager[1] = (Address)gameplay;
Address meleeRow[3] = {meleeName, mapping[0], 0};
gameplay[0] = {(Address)meleeRow, 1, 0, 1, 0};
a[0x5c8378] = 2;
events.clear();
charges = 0;
for (int scenario = 0; scenario < 6; ++scenario) {
    a[0x5c8379] = 1;
    key(0, mapping[0], 1);
    assert(consumed() && !keys);
    key(0, mapping[0], 1, .2f);
    assert(consumed() && !keys);
    a[0x5c8379] = 0;
    if (scenario == 1)
        b[0x52c031] = 0;
    if (scenario == 2)
        a[0x5c8378] = 0;
    if (scenario == 3)
        rows[0][1] = 55;
    if (scenario == 4)
        key(2, mapping[2], 1);
    if (scenario == 5) {
        apLeft = 0;
        actor[0xe01] = 8;
    }
    key(0, mapping[0], 0);
    assert(consumed() && !keys && charges == 0 && events.empty());
    key(0, mapping[0], 0);
    assert(!consumed());
    rows[0][1] = mapping[0];
    b[0x52c031] = 1;
    a[0x5c8378] = 2;
    actor[0xe01] = 0;
}
a[0x5c8379] = 1;
b[0x52c031] = 0;
key(0, mapping[0], 1);
assert(!consumed());
b[0x52c031] = 1;
key(0, mapping[0], 0);
assert(!consumed());
rows[0][1] = meleeRow[1] = 55;
key(0, 55, 1);
assert(consumed());
a[0x5c8379] = 0;
key(0, 55, 0);
assert(consumed());
rows[0][1] = mapping[0];
puts(
    "PASS MWB class 2 shared melee lifecycle, pairing after exit/switch/exhaustion, remap and handler order");
a[0x5c8378] = 1;
apLeft = 20;
charges = 0;
events.clear();
for (UInt32 i = 0; i < 3; ++i) {
    a[0x5c8379] = 1;
    key(i, mapping[i], 1);
    assert(!consumed() && !keys && seen == 12 && charges == int(i) + 1);
    a[0x5c8379] = 0;
    key(i, mapping[i], 0);
    assert(seen == 4 && events.size() == 4 * (i + 1));
}
mwb = 0;
puts(
    "PASS scoped consumption, ordinary melee pass-through, mixed holds, dropped release and MWB isolation");
assert(uniqueModules());
auto second = LoadLibraryW(L".\\NativeScopeSway.dll");
assert(second && !uniqueModules());
FreeLibrary(second);
assert(uniqueModules());
for (UInt32 dev = 0; dev < 3; dev++) {
    rows[dev][1] = 55;
    key(dev, mapping[dev], 1);
    assert(!keys);
    key(dev, 55, 1);
    assert(keys);
    rows[dev][1] = 0xff;
    key(dev, 55, 0);
    assert(!keys);
    key(dev, 0xff, 1);
    assert(!keys);
}
puts("PASS live remap, unbind, release, duplicate registration and registration failure");
Msg init{"F4SE", 1, 0, nullptr};
message(&init);
assert(!tts && !mwb);
void *probe = (void *)original;
assert(!claim(&probe, (void *)handler, (void *)update) && probe == (void *)original);
puts("PASS duplicate module, missing TTS and occupied slot");
unsupported = true;
wcscpy_s(logname, L"unsupported.log");
message(&init);
assert(mwb && tts && original == fakeUpdate);
std::ifstream stream("unsupported.log");
std::string row, last;
while (std::getline(stream, row))
    last += row;
assert(last.find("unsupported MWB profile") != std::string::npos);
auto legacy = LoadLibraryW(L".\\backup\\TFTrueScopeStability.dll");
if (legacy) {
    assert(!uniqueModules());
    FreeLibrary(legacy);
    puts("PASS legacy DLL refusal");
}
puts("PASS unsupported MWB image refused before native fallback");
// Exercise the real slot claim against a synthetic player table.
for (unsigned scenario = 0; scenario < 6; scenario++) {
    game = (Address)exe.data();
    tts = (Address)b.data();
    mwb = scenario == 1 ? (Address)a.data() : 0;
    Sig sites[] = {
#include "sites.inc"
    };
    populate(sites);
    exe[0x1657de0] = 0xe9;
    exe[0x1658240] = 0xe9;
    auto slot = (Address *)(game + 0x256ce30);
    *slot = game + 0xd61dd0;
    if (scenario == 2)
        *slot = (Address)fakeUpdate;
    if (scenario == 3)
        exe[0xddd630] ^= 1;
    if (scenario == 4)
        b[0x45608] ^= 1;
    if (scenario == 5)
        exe[0x6cd6d0] ^= 1;
    Address beforeSlot = *slot;
    installed = false;
    inputSafe = false;
    activate();
    bool pass = scenario < 2 || scenario == 3;
    assert(installed == pass && *slot == (pass ? (Address)update : beforeSlot));
    assert(inputSafe == (scenario < 2));
    if (scenario == 0) {
        Msg start{"F4SE", 7, 0, nullptr};
        message(&start);
        assert(!registered && installed);
        *reinterpret_cast<Address *>(game + 0x31f0b80) = (Address)controls;
        Msg ready{"F4SE", 9, 0, nullptr};
        message(&ready);
        assert(registered && installed && list.count == 2);
        *reinterpret_cast<Address *>(game + 0x31f0b80) = 0;
    }
}
puts(
    "PASS startup through real slot claim on fixture, missing then ready controls, allocator detours, competing owner, degraded observer and fatal guards");

