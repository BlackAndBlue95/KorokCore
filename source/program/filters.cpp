#include <cstddef>
#include <cstring>
#include <atomic>

#include "core.hpp"
#include "nn/os.hpp"

extern "C" {
    extern char korok_tag_stubs[];
    struct TagJump {
        void* target;
        uint64_t tagged;
    };
    TagJump korok_tag_push(uint32_t index, uintptr_t lr);
    uintptr_t korok_tag_pop(void);
}

namespace kc {
namespace {
    constexpr uint32_t NameBuffer = 256;

    constinit Callbacks<kc_spawn_fn> spawns;
    constinit Callbacks<kc_damage_filter_fn> damages;
    constinit Callbacks<kc_anim_filter_fn> anims;
    constinit Callbacks<kc_cook_fn> cooks;

    // the source tag of the innermost tagged entry on each thread, keyed by the thread handle; each entry keeps the
    // return address it replaced and the tag it hid
    constexpr size_t ThreadSlots = 16, TagDepth = 8;
    struct TagFrame {
        uintptr_t lr;
        kc_spawn_source source;
    };
    struct SourceTag {
        std::atomic<void*> thread;
        kc_spawn_source source;
        uint32_t depth;
        TagFrame frames[TagDepth];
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

        // actors are created on several threads; the game only hashes the name (main+0xababd4)
        char buf[NameBuffer];
        std::memcpy(buf, *name, n + 1);
        const kc_spawn_source source = CurrentSource();
        if (!spawns.RunWhile(buf, NameBuffer, ctx, source)) {
            if (out) *out = uint32_t(-1);
            return 0;
        }

        const char* rewritten = buf;
        return CreateNext(mgr, kind, &rewritten, ctx, out, flag);
    }

    // the walk's frame at its create: registers, sp offset of the entry's name, x29 offsets below
    struct WalkFrame {
        uint8_t mgr, kind;
        uint16_t entryName;
        uint16_t nameSlot, ctx, out, text;
        bool callsWhenSet;
    };
    constexpr WalkFrame Walk121 = {21, 15, 0x138, 0x28, 0xa8, 0x30, 0xf8, true};
    constexpr WalkFrame Walk143 = {27, 21, 0x130, 0x50, 0xd8, 0xdc, 0, false};
    constexpr size_t TextSize = 0x40, TextData = 0xc;

    // 1.2.1 inlines the create for path names, 1.4.3 for plain names; both are sent to the call
    uintptr_t WalkCreate(kc_regs* r, uintptr_t site, void*) {
        const WalkFrame& f = game::build == game::Build::V143 ? Walk143 : Walk121;
        const bool plain = static_cast<uint8_t>(r->x[8]) != 0;
        if (plain == f.callsWhenSet) return site + (game::WalkCreateBlock - game::WalkCreateTest);
        if (spawns.count == 0) return site + 4;

        const uintptr_t fp = r->x[29];
        const char* const* entry = reinterpret_cast<const char* const*>(r->sp + f.entryName);
        const char* name = *entry;
        if (!plain) {
            // the game's own call keeps what follows the last '\', in a 64-byte string in this frame
            char* text = reinterpret_cast<char*>(fp - f.text);
            char* data = text + TextData;
            *reinterpret_cast<char**>(text) = data;
            *reinterpret_cast<int32_t*>(text + 8) = TextSize;
            data[0] = data[TextSize - 1] = 0;
            At<void (*)(void*, const char* const*)>(game::PathBaseName)(text, entry);
            data[TextSize - 1] = 0;
            name = data;
        }
        *reinterpret_cast<const char**>(fp - f.nameSlot) = name;
        r->x[0] = r->x[f.mgr];
        r->x[1] = static_cast<uint32_t>(r->x[f.kind]);
        r->x[2] = fp - f.nameSlot;
        r->x[3] = fp - f.ctx;
        r->x[4] = fp - f.out;
        r->x[5] = 0;
        return site + (game::WalkCreateCall - game::WalkCreateTest);
    }

    constexpr size_t Tags = 6;
    constexpr kc_spawn_source TagSource[Tags] = {KC_SPAWN_PLACEMENT, KC_SPAWN_DROP, KC_SPAWN_EQUIPMENT, KC_SPAWN_ATTACHMENT, KC_SPAWN_CONNECTED, KC_SPAWN_CONNECTED};
    constexpr game::Ver TagSite[Tags] = {game::PlacementWalk, game::DropCreate, game::EquipmentUserCreate, game::AttachmentCreate, game::ConnectedCreate, game::ConnectedCreateSync};
    constinit void* tagNext[Tags];
    constexpr size_t TagStubSize = 8;

    int ArmSpawn() {
        static constinit int armed = -1;
        if (armed < 0) {
            armed = AddFunc(&core, game::ActorSlotCreate, CoreOrder, reinterpret_cast<void*>(Create), reinterpret_cast<void**>(&CreateNext));
            for (size_t i = 0; armed == KC_OK && i < Tags; i++)
                armed = AddFunc(&core, TagSite[i], CoreOrder, korok_tag_stubs + i * TagStubSize, &tagNext[i]);
            if (armed == KC_OK) armed = AddBranch(&core, game::WalkCreateTest, WalkCreate, nullptr);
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
        if (!anims.RunWhile(actor, &rewritten, &value)) return 0;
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

extern "C" TagJump korok_tag_push(uint32_t index, uintptr_t lr) {
    kc::SourceTag* t = kc::TagFor(nn::os::GetCurrentThread(), true);
    if (!t || t->depth == kc::TagDepth) return {kc::tagNext[index], 0};
    t->frames[t->depth++] = {lr, t->source};
    t->source = kc::TagSource[index];
    return {kc::tagNext[index], 1};
}

// only reached through a return korok_tag_push replaced on this thread
extern "C" uintptr_t korok_tag_pop(void) {
    kc::SourceTag* t = kc::TagFor(nn::os::GetCurrentThread(), false);
    const kc::TagFrame f = t->frames[--t->depth];
    t->source = f.source;
    return f.lr;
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
