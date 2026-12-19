#include <atomic>
#include <cstring>

#include "core.hpp"

namespace kc {
namespace {
    // sead::Controller fields
    constexpr uintptr_t Pressed = 0x8, Released = 0xc, Held = 0x114, Sticks = 0x120;

    constinit std::atomic<uint32_t> buttons[MaxPlugins], sticks[MaxPlugins];
    // KC's own claims (the settings pages), apart from every plugin's
    constinit std::atomic<uint32_t> coreButtons;

    // remap[plugin][bit]: one more than the bit a press of that bit also counts as, 0 for none
    constexpr size_t MaxButtonBits = 32;
    constinit std::atomic<uint8_t> remap[MaxPlugins][MaxButtonBits];
    // the plugins that have remapped, one bit each
    constinit std::atomic<uint64_t> remapping;
    static_assert(MaxPlugins <= 64);

    struct Rumble {
        uint64_t a, b;
    };

    // injected presses: buttons in the high word, the first-frame flag and the frames left in the low word; 0 is free
    constexpr size_t MaxPresses = 8;
    constexpr uint64_t PressFrames = 0xffff;
    constexpr uint64_t PressFresh = 0x10000;
    constinit std::atomic<uint64_t> presses[MaxPresses];

    // the real input of the latest read, published as a seqlock: odd while it is being written
    constexpr size_t PadWords = sizeof(kc_pad) / 4;
    constinit std::atomic<uint32_t> padSeq;
    constinit std::atomic<uint32_t> pad[PadWords];

    void Read(void* c, kc_pad* out) {
        out->pressed = Field<uint32_t>(c, Pressed);
        out->released = Field<uint32_t>(c, Released);
        out->held = Field<uint32_t>(c, Held);
        memcpy(out->left, &Field<float>(c, Sticks), sizeof(out->left));
        memcpy(out->right, &Field<float>(c, Sticks + 8), sizeof(out->right));
    }

    void MoveBit(uint32_t& word, uint32_t from, uint32_t to) {
        if (word & from) word = (word & ~from) | to;
    }

    void MoveBits(void* c, uint32_t from, uint32_t to) {
        MoveBit(Field<uint32_t>(c, Pressed), from, to);
        MoveBit(Field<uint32_t>(c, Released), from, to);
        MoveBit(Field<uint32_t>(c, Held), from, to);
    }

    void Publish(const kc_pad& p) {
        uint32_t w[PadWords];
        memcpy(w, &p, sizeof(w));
        padSeq.fetch_add(1, std::memory_order_acq_rel);
        for (size_t i = 0; i < PadWords; i++) pad[i].store(w[i], std::memory_order_relaxed);
        padSeq.fetch_add(1, std::memory_order_release);
    }

    // the first frame sets the pressed edge; later frames only hold the bits, so the game sees one press and one release
    void Inject(void* c, std::atomic<uint64_t>& slot) {
        const uint64_t v = slot.load(std::memory_order_acquire);
        if (!(v & PressFrames)) return;
        const uint32_t bits = static_cast<uint32_t>(v >> 32);
        if (v & PressFresh) Field<uint32_t>(c, Pressed) |= bits;
        Field<uint32_t>(c, Held) |= bits;
        Field<uint32_t>(c, Released) &= ~bits;
        const uint64_t left = (v & PressFrames) - 1;
        slot.store(left ? (uint64_t(bits) << 32) | left : 0, std::memory_order_release);
    }

    // after the game's read, so the next read's previous-held word is the masked one and pressed/released stay consistent
    void Calculated(void* c) {
        kc_pad real;
        Read(c, &real);
        Publish(real);
        uint32_t mask = coreButtons.load(std::memory_order_relaxed), stick = 0;
        for (size_t i = 0; i < MaxPlugins; i++) {
            mask |= buttons[i].load(std::memory_order_relaxed);
            stick |= sticks[i].load(std::memory_order_relaxed);
        }
        Field<uint32_t>(c, Pressed) &= ~mask;
        Field<uint32_t>(c, Released) &= ~mask;
        Field<uint32_t>(c, Held) &= ~mask;
        if (stick & KC_STICK_LEFT) Field<float>(c, Sticks) = Field<float>(c, Sticks + 4) = 0;
        if (stick & KC_STICK_RIGHT) Field<float>(c, Sticks + 8) = Field<float>(c, Sticks + 12) = 0;
        for (uint64_t left = remapping.load(std::memory_order_relaxed); left; left &= left - 1) {
            const size_t i = size_t(__builtin_ctzll(left));
            for (size_t b = 0; b < MaxButtonBits; b++)
                if (const uint32_t to = remap[i][b].load(std::memory_order_relaxed)) MoveBits(c, 1u << b, 1u << (to - 1));
        }
        for (auto& slot : presses) Inject(c, slot);
    }

    uint64_t (*CalcNext)(void*);
    uint64_t Calc(void* c) {
        const uint64_t r = CalcNext(c);
        if (c == kc_controller()) Calculated(c);
        return r;
    }

    void (*MgrCalcNext)(void*);
    void MgrCalc(void* mgr) {
        MgrCalcNext(mgr);
        if (void* c = kc_controller()) Calculated(c);
    }

    // the player's controls read the controller's three words; the reads are KorokCore's from the first filter on
    struct ButtonRead {
        game::Ver site;
        uintptr_t field;
        uint32_t kind, reg;
    };
    constexpr ButtonRead ButtonReads[] = {
        {game::MapPressed, Pressed, KC_BUTTONS_PRESSED, 8},
        {game::MapHeld, Held, KC_BUTTONS_HELD, 9},
        {game::MapReleased, Released, KC_BUTTONS_RELEASED, 8},
    };
    // 1.4.3's words, in the order above, and where the replaced tbnz on pressed bit 0 goes
    constexpr uint32_t MapReadRegs[] = {10, 9, 8};
    constexpr uintptr_t MapReadsTaken = 0x378;
    constinit Callbacks<kc_buttons_fn> filters;

    uintptr_t MapRead(kc_regs* r, uintptr_t site, void* user) {
        const ButtonRead& read = *static_cast<const ButtonRead*>(user);
        void* c = reinterpret_cast<void*>(r->x[20]);
        uint32_t word = Field<uint32_t>(c, read.field);
        kc_pad pad;
        Read(c, &pad);
        filters.RunWhile(&word, read.kind, &pad);
        r->x[read.reg] = word;
        return site + 4;
    }

    uintptr_t MapReads(kc_regs* r, uintptr_t site, void*) {
        if (r->x[0] & 1) {
            kc_pad pad;
            Read(reinterpret_cast<void*>(r->x[20]), &pad);
            for (size_t i = 0; i < sizeof MapReadRegs / sizeof MapReadRegs[0]; i++) {
                uint32_t word = static_cast<uint32_t>(r->x[MapReadRegs[i]]);
                filters.RunWhile(&word, ButtonReads[i].kind, &pad);
                r->x[MapReadRegs[i]] = word;
            }
        }
        return r->x[10] & 1 ? site + MapReadsTaken : site + 4;
    }

    int Claim(kc_plugin* p, std::atomic<uint32_t>* claims, uint32_t value) {
        if (!p) return KC_EARGS;
        claims[p->index].store(value, std::memory_order_relaxed);
        return KC_OK;
    }
}

void ClaimCoreButtons(uint32_t mask) { coreButtons.store(mask, std::memory_order_relaxed); }

void StartInput() {
    if (game::ControllerMgrCalc)
        AddFunc(&core, game::ControllerMgrCalc, CoreOrder, reinterpret_cast<void*>(MgrCalc), reinterpret_cast<void**>(&MgrCalcNext));
    else
        AddFunc(&core, game::ControllerCalc, CoreOrder, reinterpret_cast<void*>(Calc), reinterpret_cast<void**>(&CalcNext));
}
}

void* kc_controller(void) {
    void* const* manager = *kc::At<void* const* const*>(kc::game::PadManager);
    return manager && *manager ? kc::Field<void*>(*manager, 0xa0) : nullptr;
}

bool kc_read_pad(kc_pad* out) {
    if (!out) return false;
    void* c = kc_controller();
    if (!c) {
        *out = {};
        return false;
    }
    for (;;) {
        const uint32_t seq = kc::padSeq.load(std::memory_order_acquire);
        if (!seq) {
            kc::Read(c, out);
            return true;
        }
        if (seq & 1) continue;
        uint32_t w[kc::PadWords];
        for (size_t i = 0; i < kc::PadWords; i++) w[i] = kc::pad[i].load(std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (kc::padSeq.load(std::memory_order_relaxed) != seq) continue;
        memcpy(out, w, sizeof(w));
        return true;
    }
}

int kc_claim_buttons(kc_plugin* p, uint32_t mask) { return kc::Claim(p, kc::buttons, mask); }
int kc_claim_sticks(kc_plugin* p, uint32_t sticks) { return kc::Claim(p, kc::sticks, sticks & (KC_STICK_LEFT | KC_STICK_RIGHT)); }

bool kc_input_press(uint32_t buttons, uint32_t frames) {
    if (!buttons || !frames || frames > kc::PressFrames) return false;
    const uint64_t v = (uint64_t(buttons) << 32) | kc::PressFresh | frames;
    for (auto& slot : kc::presses) {
        uint64_t expected = 0;
        if (slot.compare_exchange_strong(expected, v, std::memory_order_acq_rel)) return true;
    }
    return false;
}

int kc_on_buttons(kc_plugin* p, int order, kc_buttons_fn fn, void* user) {
    int r = kc::On(p, kc::filters, order, fn, user);
    if (r != KC_OK || kc::filters.count != 1) return r;
    if (kc::game::MapReads) {
        r = kc::AddBranch(&kc::core, kc::game::MapReads, kc::MapReads, nullptr);
    } else {
        for (const auto& read : kc::ButtonReads)
            if ((r = kc::AddBranch(&kc::core, read.site, kc::MapRead, const_cast<kc::ButtonRead*>(&read))) != KC_OK) break;
    }
    // reads already taken pass the word through while there are no filters
    if (r != KC_OK) kc::filters.count = 0;
    return r;
}

int kc_remap(kc_plugin* p, uint32_t from, uint32_t to) {
    if (!p || !from || (from & (from - 1)) || (to & (to - 1))) return KC_EARGS;
    kc::remap[p->index][__builtin_ctz(from)].store(to ? uint8_t(__builtin_ctz(to) + 1) : 0, std::memory_order_relaxed);
    if (to) kc::remapping.fetch_or(uint64_t(1) << p->index, std::memory_order_relaxed);
    return KC_OK;
}

bool kc_rumble(const char* name, float seconds, float gain) {
    if (!name) return false;
    void* const* var = *kc::At<void* const* const*>(kc::game::RumbleModuleVar);
    void* module = var ? *var : nullptr;
    if (!module) return false;
    const char* n = name;
    const kc::Rumble h = kc::At<kc::Rumble (*)(void*, const char**, int32_t, int32_t, int32_t, float, float)>(kc::game::RumblePlay)(module, &n, 0, -1, 1, seconds, gain);
    return h.a || h.b;
}

namespace kc {
    // SDK six-axis calls; the game imports the same symbols
    struct SixAxisState {
        int64_t delta, sampling;
        float acc[3], gyro[3], angle[3], dir[9];
        uint32_t attributes, pad;
    };
    static_assert(sizeof(SixAxisState) == 0x60);

    int GetSixAxisSensorHandles(uint32_t* out, int count, const uint32_t* npad, uint32_t style)
        __asm__("_ZN2nn3hid23GetSixAxisSensorHandlesEPNS0_19SixAxisSensorHandleEiRKjNS_4util10BitFlagSetILi32ENS0_12NpadStyleTagEEE");
    void StartSixAxisSensor(const uint32_t* handle) __asm__("_ZN2nn3hid18StartSixAxisSensorERKNS0_19SixAxisSensorHandleE");
    int GetSixAxisSensorStates(SixAxisState* out, int count, const uint32_t* handle)
        __asm__("_ZN2nn3hid22GetSixAxisSensorStatesEPNS0_18SixAxisSensorStateEiRKNS0_19SixAxisSensorHandleE");
    uint32_t GetNpadStyleSet(const uint32_t* npad) __asm__("_ZN2nn3hid15GetNpadStyleSetERKj");

    namespace {
        // the game's reader asks for two sensor handles per pad, and reads 16 states per call
        constexpr int32_t SensorHandles = 2;
        constexpr int32_t StateRing = 16;

        // the style index the game's reader uses for a pad: its style bits are tested in this order
        int32_t StyleIndex(uint32_t styles) {
            if (styles & 0x4) return 2;
            if (styles & 0x1) return 0;
            if (styles & 0x8) return 3;
            if (styles & 0x10) return 4;
            if (styles & 0x2) return 1;
            return 5;
        }

        struct PadSensor {
            bool live;
            int32_t index;
            uint32_t handle[SensorHandles];
        };
        constinit PadSensor pads[8] = {};
    }
}

bool kc_gyro(int32_t player, float gyro[3]) {
    if (!gyro || player < 0 || player > 7) return false;
    kc::PadSensor& pad = kc::pads[player];
    const uint32_t npad = static_cast<uint32_t>(player);
    const int32_t index = kc::StyleIndex(kc::GetNpadStyleSet(&npad));
    if (!pad.live || pad.index != index) {
        pad.live = false;
        const int count = kc::GetSixAxisSensorHandles(pad.handle, kc::SensorHandles, &npad, 1u << index);
        if (count < 1) return false;
        for (int k = 0; k < count; k++) kc::StartSixAxisSensor(&pad.handle[k]);
        pad.index = index;
        pad.live = true;
    }
    kc::SixAxisState states[kc::StateRing] = {};
    const int n = kc::GetSixAxisSensorStates(states, kc::StateRing, pad.handle);
    if (n < 1) return false;
    int newest = 0;
    for (int i = 1; i < n; i++)
        if (states[i].sampling > states[newest].sampling) newest = i;
    gyro[0] = states[newest].gyro[0];
    gyro[1] = states[newest].gyro[1];
    gyro[2] = states[newest].gyro[2];
    return true;
}
