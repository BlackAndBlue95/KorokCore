#include <atomic>
#include <cstring>

#include "core.hpp"

namespace kc {
namespace {
    // sead::Controller fields
    constexpr uintptr_t Pressed = 0x8, Released = 0xc, Held = 0x114, Sticks = 0x120;

    constinit std::atomic<uint32_t> buttons[MaxPlugins], sticks[MaxPlugins];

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

    void Publish(const kc_pad& p) {
        uint32_t w[PadWords];
        memcpy(w, &p, sizeof(w));
        padSeq.fetch_add(1, std::memory_order_acq_rel);
        for (size_t i = 0; i < PadWords; i++) pad[i].store(w[i], std::memory_order_relaxed);
        padSeq.fetch_add(1, std::memory_order_release);
    }

    // after the game's read, so the next read's previous-held word is the masked one and pressed/released stay consistent
    uint64_t (*CalcNext)(void*);
    uint64_t Calc(void* c) {
        const uint64_t r = CalcNext(c);
        if (c != kc_controller()) return r;
        kc_pad real;
        Read(c, &real);
        Publish(real);
        uint32_t mask = 0, stick = 0;
        for (size_t i = 0; i < MaxPlugins; i++) {
            mask |= buttons[i].load(std::memory_order_relaxed);
            stick |= sticks[i].load(std::memory_order_relaxed);
        }
        Field<uint32_t>(c, Pressed) &= ~mask;
        Field<uint32_t>(c, Released) &= ~mask;
        Field<uint32_t>(c, Held) &= ~mask;
        if (stick & KC_STICK_LEFT) Field<float>(c, Sticks) = Field<float>(c, Sticks + 4) = 0;
        if (stick & KC_STICK_RIGHT) Field<float>(c, Sticks + 8) = Field<float>(c, Sticks + 12) = 0;
        return r;
    }

    int Claim(kc_plugin* p, std::atomic<uint32_t>* claims, uint32_t value) {
        if (!p) return KC_EARGS;
        claims[p->index].store(value, std::memory_order_relaxed);
        return KC_OK;
    }
}

void StartInput() {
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
