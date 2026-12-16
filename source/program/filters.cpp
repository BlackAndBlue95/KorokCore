#include <array>
#include <cstddef>
#include <cstring>
#include <atomic>
#include <utility>

#include "core.hpp"
#include "nn/os.hpp"

namespace kc {
namespace {
    constexpr size_t MaxFilters = 32;
    constexpr uint32_t NameBuffer = 256;
    constexpr size_t NameSlots = 16;

    // the game's entries take up to ten argument words; each tagged entry forwards all of them
    using Entry = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);

    constinit Callbacks<kc_spawn_fn, MaxFilters> spawns;
    constinit Callbacks<kc_damage_filter_fn, MaxFilters> damages;
    constinit Callbacks<kc_anim_filter_fn, MaxFilters> anims;
    constinit Callbacks<kc_cook_fn, MaxFilters> cooks;

    // the source tag of the innermost tagged entry on each thread, keyed by the thread handle
    constexpr size_t ThreadSlots = 16;
    struct SourceTag {
        std::atomic<void*> thread;
        kc_spawn_source source;
    };
    constinit SourceTag sourceTags[ThreadSlots];

    SourceTag* TagFor(void* thread, bool claim) {
        for (size_t i = 0; i < ThreadSlots; i++) {
            void* t = sourceTags[i].thread.load(std::memory_order_acquire);
            if (t == thread) return &sourceTags[i];
            if (t == nullptr && claim) {
                void* expected = nullptr;
                if (sourceTags[i].thread.compare_exchange_strong(expected, thread, std::memory_order_acq_rel)) return &sourceTags[i];
            }
        }
        return nullptr;
    }

    kc_spawn_source CurrentSource() {
        SourceTag* t = TagFor(nn::os::GetCurrentThread(), false);
        return t ? t->source : KC_SPAWN_GENERIC;
    }

    uint64_t (*CreateNext)(void*, uint32_t, const char**, void*, uint32_t*, uint32_t);
    uint64_t Create(void* mgr, uint32_t kind, const char** name, void* ctx, uint32_t* out, uint32_t flag) {
        if (!name || !*name || spawns.count == 0) return CreateNext(mgr, kind, name, ctx, out, flag);
        const size_t n = std::strlen(*name);
        if (n >= NameBuffer) return CreateNext(mgr, kind, name, ctx, out, flag);

        static constinit char ring[NameSlots][NameBuffer];
        static constinit uint32_t cursor;
        char* buf = ring[cursor++ % NameSlots];
        std::memcpy(buf, *name, n + 1);
        const kc_spawn_source source = CurrentSource();
        for (size_t i = 0; i < spawns.count; i++)
            if (!spawns.at[i].fn(buf, NameBuffer, ctx, source, spawns.at[i].user)) {
                if (out) *out = uint32_t(-1);
                return 0;
            }

        const char* rewritten = buf;
        return CreateNext(mgr, kind, &rewritten, ctx, out, flag);
    }

    constexpr size_t Tags = 6;
    constexpr kc_spawn_source TagSource[Tags] = {KC_SPAWN_PLACEMENT, KC_SPAWN_DROP, KC_SPAWN_EQUIPMENT, KC_SPAWN_ATTACHMENT, KC_SPAWN_CONNECTED, KC_SPAWN_CONNECTED};
    constexpr uintptr_t TagSite[Tags] = {game::PlacementWalk, game::DropCreate, game::EquipmentUserCreate, game::AttachmentCreate, game::ConnectedCreate, game::ConnectedCreateSync};
    constinit Entry tagNext[Tags];

    template <size_t I> uint64_t Tagged(uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8, uint64_t a9) {
        SourceTag* t = TagFor(nn::os::GetCurrentThread(), true);
        if (!t) return tagNext[I](a0, a1, a2, a3, a4, a5, a6, a7, a8, a9);
        const kc_spawn_source prev = t->source;
        t->source = TagSource[I];
        const uint64_t r = tagNext[I](a0, a1, a2, a3, a4, a5, a6, a7, a8, a9);
        t->source = prev;
        return r;
    }

    template <size_t... I> constexpr std::array<Entry, sizeof...(I)> TaggedEntries(std::index_sequence<I...>) {
        return {&Tagged<I>...};
    }
    constexpr auto taggedEntries = TaggedEntries(std::make_index_sequence<Tags>());

    int ArmSpawn() {
        static constinit int armed = -1;
        if (armed < 0) {
            armed = AddFunc(&core, game::ActorSlotCreate, CoreOrder, reinterpret_cast<void*>(Create), reinterpret_cast<void**>(&CreateNext));
            for (size_t i = 0; armed == KC_OK && i < Tags; i++)
                armed = AddFunc(&core, TagSite[i], CoreOrder, reinterpret_cast<void*>(taggedEntries[i]), reinterpret_cast<void**>(&tagNext[i]));
        }
        return armed;
    }

    // the Life owner is at +0x18; the attacker link at +0x1170
    constexpr uintptr_t LifeOwner = 0x18, AttackerLink = 0x1170;

    // the frame's total (w9) is the sum of both calculator counters, as the game's apply stores it at life+0x18e8
    void Damage(kc_regs* r, void*) {
        const uint32_t total = static_cast<uint32_t>(r->x[9]);
        if (damages.count == 0 || total == 0) return;
        void* life = reinterpret_cast<void*>(r->x[19]);
        const kc_damage_info info = {life, static_cast<char*>(life) + AttackerLink};
        void* victim = Field<void*>(life, LifeOwner);
        int32_t damage = static_cast<int32_t>(total);
        damages.Run(victim, &damage, &info);
        r->x[9] = static_cast<uint32_t>(damage);
    }

    int ArmDamage() {
        static constinit int armed = -1;
        if (armed < 0) armed = AddInline(&core, game::DamageTotal, CoreOrder, Damage, nullptr);
        return armed;
    }

    // the AS request: the play call stores the rate into the slot's rate field, as kc_as_rate_set does
    constexpr uintptr_t RequestActor = 0, RequestCommand = 8, RequestRate = 0x14;

    uint64_t (*AsNext)(void*, uint32_t);
    // the filters' changes last for this request only
    uint64_t AsRequest(void* req, uint32_t flag) {
        if (anims.count == 0) return AsNext(req, flag);
        void* actor = Field<void*>(req, RequestActor);
        const char* command = Field<const char*>(req, RequestCommand);
        const float rate = Field<float>(req, RequestRate);
        const char* rewritten = command;
        float value = rate;
        for (size_t i = 0; i < anims.count; i++)
            if (!anims.at[i].fn(actor, &rewritten, &value, anims.at[i].user)) return 0;
        Field<const char*>(req, RequestCommand) = rewritten;
        Field<float>(req, RequestRate) = value;
        const uint64_t r = AsNext(req, flag);
        Field<const char*>(req, RequestCommand) = command;
        Field<float>(req, RequestRate) = rate;
        return r;
    }

    int ArmAnim() {
        static constinit int armed = -1;
        if (armed < 0) armed = AddFunc(&core, game::AsRequest, CoreOrder, reinterpret_cast<void*>(AsRequest), reinterpret_cast<void**>(&AsNext));
        return armed;
    }

    uint64_t (*CookNext)(void*, void*);
    uint64_t Cook(void* pouch, void* dish) {
        if (cooks.count) cooks.Run(pouch, static_cast<kc_dish*>(dish));
        return CookNext(pouch, dish);
    }

    int ArmCook() {
        static constinit int armed = -1;
        if (armed < 0) armed = AddFunc(&core, game::CookAdd, CoreOrder, reinterpret_cast<void*>(Cook), reinterpret_cast<void**>(&CookNext));
        return armed;
    }
}
}

int kc_filter_spawn(kc_plugin* p, int order, kc_spawn_fn fn, void* user) {
    if (!p || !fn) return KC_EARGS;
    if (kc::Closed()) return KC_ECLOSED;
    const int r = kc::ArmSpawn();
    return r == KC_OK ? kc::spawns.Add(order, fn, user) : r;
}

int kc_filter_damage(kc_plugin* p, int order, kc_damage_filter_fn fn, void* user) {
    if (!p || !fn) return KC_EARGS;
    if (kc::Closed()) return KC_ECLOSED;
    const int r = kc::ArmDamage();
    return r == KC_OK ? kc::damages.Add(order, fn, user) : r;
}

int kc_filter_anim(kc_plugin* p, int order, kc_anim_filter_fn fn, void* user) {
    if (!p || !fn) return KC_EARGS;
    if (kc::Closed()) return KC_ECLOSED;
    const int r = kc::ArmAnim();
    return r == KC_OK ? kc::anims.Add(order, fn, user) : r;
}

static_assert(offsetof(kc_dish, life_recover) == 0x08 && offsetof(kc_dish, kind) == 0x0c, "kc_dish matches the pouch add");
static_assert(offsetof(kc_dish, level) == 0x10 && offsetof(kc_dish, time) == 0x14, "kc_dish matches the pouch add");
static_assert(offsetof(kc_dish, effects_prev) == 0x20 && offsetof(kc_dish, effects_next) == 0x28, "kc_dish matches the pouch add");

const char* kc_cook_name(uint32_t kind) {
    if (kind >= kc::game::CookKinds) return nullptr;
    return kc::At<const char* const*>(kc::game::CookNames)[kind];
}

int kc_filter_cook(kc_plugin* p, int order, kc_cook_fn fn, void* user) {
    if (!p || !fn) return KC_EARGS;
    if (kc::Closed()) return KC_ECLOSED;
    const int r = kc::ArmCook();
    return r == KC_OK ? kc::cooks.Add(order, fn, user) : r;
}
