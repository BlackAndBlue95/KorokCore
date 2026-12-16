#include <cstring>

#include "core.hpp"

namespace kc {
namespace {
    constexpr size_t MaxCallbacks = 32;
    constexpr size_t WatchActors = 64;
    constexpr size_t WatchSlots = 16;
    constexpr size_t HoldWords = 4;
    constexpr uint32_t MaxHoldType = 32 * HoldWords;

    constexpr uintptr_t AsSlotCount = 0x18, AsGraph = 0x40;
    constexpr uintptr_t StateCommand = 0x10;
    constexpr uintptr_t StepActor = 0x38;
    constexpr uintptr_t ModelUnits = 0x28;
    constexpr uintptr_t ComponentTable = 0x228, LookArbiter = 0x318;
    // the look IK controllers: actor+0x228 +0x50 +0x20 +0x158 holds a count (+8) and entries (+0x10), each with the
    // key hash at +8 and the controller at +0x10
    constexpr uintptr_t LookSetChain[] = {0x228, 0x50, 0x20, 0x158};
    constexpr uintptr_t LookSetCount = 0x8, LookSetEntries = 0x10, LookEntryKey = 0x8, LookEntryIk = 0x10;
    constexpr uintptr_t UnitBoneMatrix = 0x78;

    // the slot's event record
    constexpr uintptr_t TriggerClamp = 0x10, Triggers = 0x18, HoldClamp = 0x20, Holds = 0x28;
    constexpr uintptr_t RecordGate = 0x30, HoldBits = 0x40, TriggerCount = 0x9c, HoldCount = 0xa0;
    constexpr uint32_t GateShift = 7;
    constexpr size_t HoldSize = 0x48, TriggerSize = 0x40;

    // the graph's index getter and value getter and setter for one value type, as vtable offsets
    struct GraphSlots {
        uintptr_t find;
        uintptr_t get;
        uintptr_t set;
    };
    constexpr GraphSlots GraphString = {0x280, 0x160, 0x60};
    constexpr GraphSlots GraphInt = {0x288, 0x168, 0x68};
    constexpr GraphSlots GraphFloat = {0x290, 0x170, 0x70};
    constexpr GraphSlots GraphBool = {0x298, 0xe8, 0x78};
    constexpr GraphSlots GraphVec3 = {0x2a0, 0x180, 0x80};

    // the game's AS play request; -1 in both options keeps the game's defaults, zero flags change nothing
    struct PlayRequest {
        void* actor;
        const char* command;
        uint32_t partial;
        float rate;
        float options[2];
        uint8_t flags[8];
        void* who;
    };
    static_assert(sizeof(PlayRequest) == 0x30);

    // the look IK request: bone and variation hashes, mode 1, the world target, and kind 2
    struct LookRequest {
        uint32_t bone;
        uint32_t variation;
        int32_t mode;
        float target[3];
        uint8_t pad[0xc];
        uint32_t kind;
    };
    static_assert(sizeof(LookRequest) == 0x28);

    constinit Callbacks<kc_anim_event_fn, MaxCallbacks> animEvent;

    // the last hold and trigger state of each slot of one actor; actor null is a free entry
    struct Watch {
        void* actor;
        uint32_t gate[WatchSlots];
        uint32_t hold[WatchSlots][HoldWords];
    };
    constinit Watch watch[WatchActors];

    // the actor's entry, or a new one when create is set; null when the table is full
    Watch* WatchOf(void* actor, bool create) {
        Watch* empty = nullptr;
        for (Watch& w : watch) {
            if (w.actor == actor) return &w;
            if (!w.actor && !empty) empty = &w;
        }
        if (!create || !empty) return nullptr;
        *empty = {};
        empty->actor = actor;
        return empty;
    }

    // the actor was deleted: its entry is free again
    void EvictActor(void* actor, uint32_t, void*) {
        if (Watch* w = WatchOf(actor, false)) w->actor = nullptr;
    }

    // a list index past its clamp reads entry 0, as the game's own walk does
    void Scan(void* actor, void* as) {
        const int32_t slots = Field<int32_t>(as, AsSlotCount);
        Watch* w = WatchOf(actor, false);
        for (int32_t s = 0; s < slots && s < static_cast<int32_t>(WatchSlots); s++) {
            void* record = At<void* (*)(void*, int32_t)>(game::AsSlotRecord)(as, s);
            if (!record) continue;
            uint32_t next[HoldWords] = {};
            char* holds = Field<char*>(record, Holds);
            const uint32_t holdCount = Field<uint32_t>(record, HoldCount);
            const uint32_t holdClamp = Field<uint32_t>(record, HoldClamp);
            for (uint32_t i = 0; holds && i < holdCount; i++) {
                void* entry = holds + (i < holdClamp ? i : 0) * HoldSize;
                const uint32_t type = At<uint32_t (*)(void*, void*)>(game::HoldType)(record, entry);
                if (type >= MaxHoldType) continue;
                const uint32_t word = type >> 5, bit = 1u << (type & 31);
                if (Field<uint32_t>(record, HoldBits + 4 * word) & bit) next[word] |= bit;
            }
            const uint32_t gate = (Field<uint32_t>(record, RecordGate) >> GateShift) & 1;
            bool active = gate != 0;
            for (uint32_t i = 0; i < HoldWords; i++) active = active || next[i] != 0;
            if (!w && !active) continue;
            if (!w) w = WatchOf(actor, true);
            if (!w) continue;
            for (uint32_t i = 0; i < HoldWords; i++) {
                const uint32_t fresh = next[i] & ~w->hold[s][i];
                for (uint32_t bit = 0; bit < 32; bit++) {
                    if (fresh & (1u << bit)) animEvent.Run(actor, i * 32 + bit, false);
                }
                w->hold[s][i] = next[i];
            }
            if (gate && !w->gate[s]) {
                char* triggers = Field<char*>(record, Triggers);
                const uint32_t triggerCount = Field<uint32_t>(record, TriggerCount);
                const uint32_t triggerClamp = Field<uint32_t>(record, TriggerClamp);
                for (uint32_t i = 0; triggers && i < triggerCount; i++) {
                    void* entry = triggers + (i < triggerClamp ? i : 0) * TriggerSize;
                    animEvent.Run(actor, At<uint32_t (*)(void*, void*)>(game::TriggerType)(record, entry), true);
                }
            }
            w->gate[s] = gate;
        }
    }

    // after the actor's animation step: x19 is the step
    void AnimStepped(kc_regs* r, void*) {
        void* step = reinterpret_cast<void*>(r->x[19]);
        void* actor = Field<void*>(step, StepActor);
        void* as = actor ? At<void* (*)(void*)>(game::AsOf)(actor) : nullptr;
        if (as) Scan(actor, as);
    }

    // the graph's index getter returns the index, or a negative value when the name is missing
    int32_t GraphIndex(void* graph, const char* name, uintptr_t find) {
        if (!graph || !name) return -1;
        void** vt = *static_cast<void***>(graph);
        const int i = reinterpret_cast<int (*)(void*, const char**)>(vt[find / 8])(graph, &name);
        return i < 0 ? -1 : i;
    }

    // the value getter of one type, called by name on the graph
    // the type's index getter finds the name first; the value getter then reads it
    template <typename R> bool GetGraph(void* graph, const char* name, const GraphSlots& slots, R* out) {
        if (!out || GraphIndex(graph, name, slots.find) < 0) return false;
        void** vt = *static_cast<void***>(graph);
        *out = reinterpret_cast<R (*)(void*, const char**)>(vt[slots.get / 8])(graph, &name);
        return true;
    }

    template <typename V> bool SetGraph(void* graph, const char* name, V value, const GraphSlots& slots) {
        const int32_t i = GraphIndex(graph, name, slots.find);
        if (i < 0) return false;
        void** vt = *static_cast<void***>(graph);
        reinterpret_cast<void (*)(void*, int, V)>(vt[slots.set / 8])(graph, i, value);
        return true;
    }

    bool ValidSlot(void* as, int32_t slot) { return as && slot >= 0 && slot < Field<int32_t>(as, AsSlotCount); }

    uint32_t NameHash(const char* s) {
        uint32_t h = 0;
        const char* n = s;
        At<void (*)(uint32_t*, const char**)>(game::NameHash)(&h, &n);
        return h;
    }
}
}

using kc::At;
using kc::Field;

void* kc_as_object(void* actor) { return actor ? At<void* (*)(void*)>(kc::game::AsOf)(actor) : nullptr; }

void* kc_as_graph(void* actor) {
    void* as = kc_as_object(actor);
    return as ? Field<void*>(as, kc::AsGraph) : nullptr;
}

const char* kc_as_command(void* actor, int32_t slot) {
    void* as = kc_as_object(actor);
    if (!kc::ValidSlot(as, slot)) return nullptr;
    void* state = At<void* (*)(void*, int32_t)>(kc::game::AsSlotState)(as, slot);
    return state ? Field<const char*>(state, kc::StateCommand) : nullptr;
}

bool kc_as_frame(void* actor, int32_t slot, float* out) {
    void* as = kc_as_object(actor);
    if (!out || !kc::ValidSlot(as, slot)) return false;
    *out = At<float (*)(void*, int32_t)>(kc::game::AsFrame)(as, slot);
    return true;
}

bool kc_as_length(void* actor, int32_t slot, float* out) {
    void* as = kc_as_object(actor);
    if (!out || !kc::ValidSlot(as, slot)) return false;
    *out = At<float (*)(void*, int32_t)>(kc::game::AsLength)(as, slot);
    return true;
}

bool kc_as_frame_set(void* actor, int32_t slot, float frame, bool all_slots) {
    void* as = kc_as_object(actor);
    if (!as || (!all_slots && !kc::ValidSlot(as, slot))) return false;
    At<void (*)(void*, int32_t, float, uint32_t)>(kc::game::AsSetFrame)(actor, slot, frame, all_slots ? 1u : 0u);
    return true;
}

bool kc_as_rate_set(void* actor, int32_t slot, float rate) {
    void* as = kc_as_object(actor);
    if (!kc::ValidSlot(as, slot)) return false;
    At<void (*)(void*, int32_t, float)>(kc::game::AsSetRate)(as, slot, rate);
    return true;
}

bool kc_as_play(void* actor, const char* command, uint32_t partial, float rate) {
    if (!actor || !command) return false;
    kc::PlayRequest request = {actor, command, partial, rate, {-1.0f, -1.0f}, {}, nullptr};
    return At<uint32_t (*)(kc::PlayRequest*, uint32_t)>(kc::game::AsRequest)(&request, 0) & 1;
}

bool kc_graph_get_int(void* graph, const char* name, int32_t* out) { return kc::GetGraph(graph, name, kc::GraphInt, out); }

bool kc_graph_get_string(void* graph, const char* name, const char** out) {
    const char* value;
    if (!out || !kc::GetGraph(graph, name, kc::GraphString, &value) || !value) return false;
    *out = value;
    return true;
}

bool kc_graph_get_float(void* graph, const char* name, float* out) { return kc::GetGraph(graph, name, kc::GraphFloat, out); }

bool kc_graph_get_bool(void* graph, const char* name, bool* out) {
    const uint8_t* value;
    if (!out || !kc::GetGraph(graph, name, kc::GraphBool, &value) || !value) return false;
    *out = *value != 0;
    return true;
}

bool kc_graph_get_vec3(void* graph, const char* name, float out[3]) {
    const float* value;
    if (!out || !kc::GetGraph(graph, name, kc::GraphVec3, &value) || !value) return false;
    memcpy(out, value, 3 * sizeof(float));
    return true;
}

bool kc_graph_set_int(void* graph, const char* name, int32_t value) { return kc::SetGraph(graph, name, value, kc::GraphInt); }
bool kc_graph_set_string(void* graph, const char* name, const char* value) { return kc::SetGraph(graph, name, value, kc::GraphString); }
bool kc_graph_set_float(void* graph, const char* name, float value) { return kc::SetGraph(graph, name, value, kc::GraphFloat); }
bool kc_graph_set_bool(void* graph, const char* name, bool value) { return kc::SetGraph(graph, name, value, kc::GraphBool); }
bool kc_graph_set_vec3(void* graph, const char* name, const float value[3]) { return kc::SetGraph(graph, name, value, kc::GraphVec3); }

bool kc_bone_matrix(void* actor, const char* bone, float out[12]) {
    void* model = actor && bone && out ? At<void* (*)(void*)>(kc::game::ModelOf)(actor) : nullptr;
    if (!model) return false;
    // the low half is the unit, the high half the bone within it
    const char* name = bone;
    const uint32_t index = At<uint32_t (*)(void*, const char**)>(kc::game::BoneIndex)(model, &name);
    const uint32_t unit = index & 0xffff, boneIndex = index >> 16;
    if (unit == 0xffff || boneIndex == 0xffff) return false;
    void** units = Field<void**>(model, kc::ModelUnits);
    void* object = *static_cast<void**>(units[unit]);
    void** vt = *static_cast<void***>(object);
    reinterpret_cast<void (*)(void*, float*, int32_t)>(vt[kc::UnitBoneMatrix / 8])(object, out, static_cast<int16_t>(boneIndex));
    return true;
}

namespace kc {
namespace {
    void* LookIk(void* actor, uint32_t key) {
        void* set = actor;
        for (uintptr_t off : LookSetChain)
            set = set ? Field<void*>(set, off) : nullptr;
        if (!set) return nullptr;
        const int32_t count = Field<int32_t>(set, LookSetCount);
        void* const* entries = Field<void* const*>(set, LookSetEntries);
        for (int32_t i = 0; entries && i < count; i++) {
            if (entries[i] && Field<uint32_t>(entries[i], LookEntryKey) == key) return Field<void*>(entries[i], LookEntryIk);
        }
        return nullptr;
    }
}
}

bool kc_look_at(void* actor, const float target[3]) {
    void* table = actor ? Field<void*>(actor, kc::ComponentTable) : nullptr;
    void* arbiter = table ? Field<void*>(table, kc::LookArbiter) : nullptr;
    if (!arbiter) return false;
    static uint32_t head, variation;
    if (!head) {
        head = kc::NameHash("Head");
        variation = kc::NameHash("Default");
    }
    if (!target) {
        const uint32_t off[3] = {head, 1, 2};
        At<void (*)(void*, const uint32_t*)>(kc::game::LookDeactivate)(arbiter, off);
        return true;
    }
    kc::LookRequest request = {head, variation, 1, {target[0], target[1], target[2]}, {}, 2};
    At<void (*)(void*, kc::LookRequest*)>(kc::game::LookActivate)(arbiter, &request);
    return true;
}

bool kc_look_update(void* actor, const float target[3]) {
    void* table = actor && target ? Field<void*>(actor, kc::ComponentTable) : nullptr;
    void* arbiter = table ? Field<void*>(table, kc::LookArbiter) : nullptr;
    if (!arbiter) return false;
    static uint32_t head;
    if (!head) head = kc::NameHash("Head");
    // the look node's own update leaves the variation unset
    kc::LookRequest request = {head, 0, 1, {target[0], target[1], target[2]}, {}, 2};
    At<void (*)(void*, kc::LookRequest*)>(kc::game::LookUpdate)(arbiter, &request);
    return true;
}

bool kc_look_ik(void* actor, const char* key, const float target[3]) {
    void* ik = actor && key && target ? kc::LookIk(actor, kc::NameHash(key)) : nullptr;
    if (!ik) return false;
    if (!(At<uint32_t (*)(void*)>(kc::game::LookIkRunning)(ik) & 1)) At<void (*)(void*, uint32_t)>(kc::game::LookIkOn)(ik, 1);
    At<void (*)(void*, const float*)>(kc::game::LookIkTarget)(ik, target);
    return true;
}

int kc_on_anim_event(kc_plugin* p, kc_anim_event_fn fn, void* user) {
    int r = kc::On(p, kc::animEvent, 0, fn, user);
    if (r != KC_OK || kc::animEvent.count != 1) return r;
    if ((r = kc::AddInline(&kc::core, kc::game::AnimStepEnd, kc::CoreOrder, kc::AnimStepped, nullptr)) != KC_OK ||
        (r = kc_on_actor_deleting(p, kc::EvictActor, nullptr)) != KC_OK) {
        kc::animEvent.count = 0;
        return r;
    }
    return KC_OK;
}
