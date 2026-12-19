#include <algorithm>
#include <array>
#include <cstdlib>
#include <utility>

#include "core.hpp"

extern "C" {
    extern char __code_start__[], __code_end__[];
    extern char korok_func_stubs[], korok_branch_stubs[];
    constinit uintptr_t korok_func_heads[128];
    uintptr_t korok_branch_run(kc_regs* r, uint32_t slot);
}

namespace kc {
namespace {
    enum Kind : uint8_t { Func, Inline, Branch, Kinds };

    constexpr size_t Slots[Kinds] = {128, 96, 96};
    constexpr size_t MostSlots = std::max({Slots[Func], Slots[Inline], Slots[Branch]});
    constexpr size_t StubSize = 16;

    static_assert(sizeof(korok_func_heads) / sizeof(*korok_func_heads) == Slots[Func]);
    static_assert(sizeof(kc_regs) == sizeof(exl::hook::InlineFloatCtx) && offsetof(kc_regs, x) == 0x200);

    struct Handler {
        const kc_plugin* owner;
        int order;
        void* fn;
        void* user;
        void** orig;
    };

    struct Site {
        uintptr_t offset;
        uintptr_t at;
        uintptr_t next;
        size_t size;
        Kind kind;
        bool armed;
        uint16_t slot;
        List<Handler> handlers;
    };

    constinit Site sites[Slots[Func] + Slots[Inline] + Slots[Branch]];
    constinit size_t siteCount;
    constinit size_t used[Kinds];
    constinit Site* bySlot[Kinds][MostSlots];
    constinit bool live;

    template <size_t I> void RunInline(exl::hook::InlineFloatCtx* ctx) {
        auto* r = reinterpret_cast<kc_regs*>(ctx);
        r->sp = reinterpret_cast<uintptr_t>(ctx) + sizeof(kc_regs);
        const Site& s = *bySlot[Inline][I];
        const uint32_t n = s.handlers.Size();
        const Handler* h = s.handlers.Items();
        for (uint32_t i = 0; i < n; i++) reinterpret_cast<kc_regs_fn>(h[i].fn)(r, h[i].user);
    }

    template <size_t... I> constexpr std::array<exl::hook::InlineFloatCallback, sizeof...(I)> InlineEntries(std::index_sequence<I...>) {
        return {&RunInline<I>...};
    }
    constexpr auto inlineEntries = InlineEntries(std::make_index_sequence<Slots[Inline]>());

    uintptr_t Stub(const Site& s) {
        return reinterpret_cast<uintptr_t>((s.kind == Func ? korok_func_stubs : korok_branch_stubs) + s.slot * StubSize);
    }

    // exlaunch writes one B when the target is in reach, else LDR X17 / BR X17 / .quad, after a NOP when the site is not 8-aligned
    size_t PatchSize(uintptr_t at, uintptr_t target) {
        const int64_t words = (static_cast<int64_t>(target) - static_cast<int64_t>(at)) >> 2;
        if (std::llabs(words) < (0x03ffffff >> 1)) return 4;
        return at & 7 ? 20 : 16;
    }

    size_t SiteSize(const Site& s) {
        if (s.kind != Inline) return PatchSize(s.at, Stub(s));
        // inline entries are in exlaunch's JIT pool, inside this module's code
        return std::max(PatchSize(s.at, reinterpret_cast<uintptr_t>(__code_start__)), PatchSize(s.at, reinterpret_cast<uintptr_t>(__code_end__)));
    }

    const char* Owner(const Site& s) { return s.handlers.Items()[0].owner->name; }

    [[noreturn]] void Refuse(const Site& s, const char* why, const Site* other = nullptr) {
        if (other)
            kc_log("korokcore: %s's hook at main+%#lx %s %s's at main+%#lx", Owner(s), s.offset, why, Owner(*other), other->offset);
        else
            kc_log("korokcore: %s's hook at main+%#lx %s", Owner(s), s.offset, why);
        EXL_ABORT("korokcore hook");
    }

    // each function handler's orig is the next handler, the last one's the game's moved code
    void Chain(Site& s) {
        if (s.kind != Func || !s.armed) return;
        const uint32_t n = s.handlers.Size();
        const Handler* h = s.handlers.Items();
        for (uint32_t i = 0; i < n; i++) *h[i].orig = i + 1 < n ? h[i + 1].fn : reinterpret_cast<void*>(s.next);
        korok_func_heads[s.slot] = reinterpret_cast<uintptr_t>(h[0].fn);
    }

    void Arm(Site& s) {
        s.at = exl::util::modules::GetTargetOffset(s.offset);
        s.size = SiteSize(s);
        for (size_t i = 0; i < siteCount; i++) {
            const Site& o = sites[i];
            if (o.armed && s.at < o.at + o.size && o.at < s.at + s.size) Refuse(s, "overlaps", &o);
        }
        switch (s.kind) {
        case Func:
            s.next = exl::hook::nx64::Hook(s.at, Stub(s), true);
            break;
        case Inline:
            exl::hook::HookInline(s.at, inlineEntries[s.slot]);
            break;
        case Branch:
            if (s.size != 4) Refuse(s, "is out of branch reach");
            exl::patch::CodePatcher(s.offset).BranchInst(reinterpret_cast<void*>(Stub(s)));
            break;
        default:
            break;
        }
        s.armed = true;
        Chain(s);
    }

    Site* Find(uintptr_t offset) {
        for (size_t i = 0; i < siteCount; i++)
            if (sites[i].offset == offset) return &sites[i];
        return nullptr;
    }

    int Add(Kind kind, const kc_plugin* p, uintptr_t offset, int order, void* fn, void* user, void** orig) {
        if (!p || !offset || !fn || (kind == Func && !orig)) return KC_EARGS;
        if (Closed()) return KC_ECLOSED;
        Site* s = Find(offset);
        if (s && (s->kind != kind || kind == Branch)) return KC_ECONFLICT;
        const bool fresh = !s;
        if (fresh) {
            if (used[kind] == Slots[kind]) {
                kc_log("korokcore: %s's hook at main+%#lx: all %zu sites of its kind are taken", p->name, offset, Slots[kind]);
                return KC_EFULL;
            }
            s = &sites[siteCount];
            s->offset = offset;
            s->kind = kind;
            s->slot = uint16_t(used[kind]);
        }
        const int r = s->handlers.Add({p, order, fn, user, orig});
        if (r != KC_OK) return r;
        // a new site counts once it has its handler
        if (fresh) {
            siteCount++;
            used[kind]++;
            bySlot[kind][s->slot] = s;
        }
        if (s->armed) Chain(*s);
        else if (live) Arm(*s);
        return KC_OK;
    }
}

int AddFunc(const kc_plugin* p, uintptr_t offset, int order, void* fn, void** orig) {
    return Add(Func, p, offset, order, fn, nullptr, orig);
}

int AddInline(const kc_plugin* p, uintptr_t offset, int order, kc_regs_fn fn, void* user) {
    return Add(Inline, p, offset, order, reinterpret_cast<void*>(fn), user, nullptr);
}

int AddBranch(const kc_plugin* p, uintptr_t offset, kc_branch_fn fn, void* user) {
    return Add(Branch, p, offset, 0, reinterpret_cast<void*>(fn), user, nullptr);
}

namespace {
    uintptr_t SlotCall(kc_regs*, uintptr_t site, void* user) {
        const uintptr_t* pair = static_cast<const uintptr_t*>(user);
        return site + (pair[1] - pair[0]);
    }
}

int ForceSlotCall(const uintptr_t (&pair)[2]) {
    return AddBranch(&core, pair[0], SlotCall, const_cast<uintptr_t*>(pair));
}

void ArmHooks() {
    for (size_t i = 0; i < siteCount; i++)
        if (!sites[i].armed) Arm(sites[i]);
    live = true;
}

void CountSites(size_t (&n)[3], size_t (&of)[3]) {
    for (size_t k = 0; k < Kinds; k++) {
        n[k] = used[k];
        of[k] = Slots[k];
    }
}

void CountHooks(const kc_plugin* p, size_t (&n)[3]) {
    n[0] = n[1] = n[2] = 0;
    for (size_t i = 0; i < siteCount; i++) {
        const uint32_t m = sites[i].handlers.Size();
        const Handler* h = sites[i].handlers.Items();
        for (uint32_t j = 0; j < m; j++)
            if (h[j].owner == p) n[sites[i].kind]++;
    }
}
}

extern "C" uintptr_t korok_branch_run(kc_regs* r, uint32_t slot) {
    const kc::Site& s = *kc::bySlot[kc::Branch][slot];
    const kc::Handler& h = s.handlers.Items()[0];
    return reinterpret_cast<kc_branch_fn>(h.fn)(r, s.at, h.user);
}

int kc_hook_func(kc_plugin* p, uintptr_t offset, int order, void* fn, void** orig) {
    return kc::AddFunc(p, offset, order, fn, orig);
}

int kc_hook_inline(kc_plugin* p, uintptr_t offset, int order, kc_regs_fn fn, void* user) {
    return kc::AddInline(p, offset, order, fn, user);
}

int kc_hook_branch(kc_plugin* p, uintptr_t offset, kc_branch_fn fn, void* user) {
    return kc::AddBranch(p, offset, fn, user);
}
