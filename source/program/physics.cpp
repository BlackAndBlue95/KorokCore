#include <cmath>
#include <cstddef>
#include <cstring>

#include "core.hpp"

namespace kc {
namespace {
    constexpr size_t QuerySize = 0x12d0;
    constexpr float RayDistance = 0.1f;
    constexpr uint16_t RayFlag = 0x20;
    // filter 0 of the game's filter list, HitAll
    constexpr uint32_t HitAll = 0;
    constexpr uint32_t HitEntryFlag = 1;
    constexpr uint32_t HitListOffset = 0x28;
    constexpr uint32_t HitEntryStride = 0x10;
    constexpr uint32_t HitListCount = 0x08;
    constexpr uint32_t HitListCap = 0x20;
    constexpr size_t ContactEntryStride = 0x10;

    // controller wrapper: its node (+8), the node's context (+0x18); the ground body is at +0x148 of the context's
    // inner record (+0x2b8), or of the context itself when it has none
    constexpr uintptr_t ControllerNode = 0x8, NodeContext = 0x18, ContextInner = 0x2b8, GroundBody = 0x148;

    // character body: its motion record (+0x60) holds the angular velocity at +0x50 when flag 0x100 of +0xd4 is set,
    // otherwise the body's own copy at +0x104 is current
    constexpr uintptr_t MotionRecord = 0x60, MotionFlags = 0xd4, MotionAngular = 0x50, BodyAngular = 0x104;
    constexpr uint32_t MotionAngularLive = 0x100;
    // the same for the matrix (+8, flag 0x40) and the linear velocity (+0x44, flag 0x80), which the game reads from
    // the record under the body's lock (+0x78); the body's own copies are at +0x98 and +0xf8
    constexpr uintptr_t MotionMatrix = 0x8, MotionLinear = 0x44, BodyMatrix = 0x98, BodyLinear = 0xf8, BodyLock = 0x78;
    constexpr uint32_t MotionMatrixLive = 0x40, MotionLinearLive = 0x80;
    constexpr uintptr_t MotionMass = 0x68, BodyMass = 0x130;
    constexpr uint32_t MotionMassLive = 0x10;
    // the controller node's virtuals that return its 3x4 matrix and take the direction it faces next
    constexpr uintptr_t NodeMatrixVt = 0xd0, NodeFrontVt = 0x48;
    constexpr float Pi = 3.14159265f, Radians = Pi / 180;

    // the actor's live physics entity; its layer is the low six bits of +8
    constexpr uintptr_t BodyEntity = 0x140, EntityLayer = 0x8;
    constexpr uint32_t LayerBits = 0x3f;

    // the layer mask table: count and mask array
    constexpr uintptr_t MaskCount = 0x40, MaskArray = 0x48;

    // a cast query: its flag word, the hit fraction and the hit list
    constexpr uintptr_t QueryFlags = 0x110, QueryFraction = 0x68, QueryHits = 0x70;

    // the controller's water object: state (bit 0 in water), depth valid, depth, and the float switches
    constexpr uintptr_t WaterState = 0x19c, WaterDepthValid = 0x188, WaterDepth = 0x118, WaterEnable = 0x190, WaterKeep = 0x192;

    // the physics component's named bodies: count, table, and the body in each table entry
    constexpr uintptr_t BodyCount = 0x78, BodyTable = 0x80, EntryBody = 0x8;

    // a contact's owner holds its actor link component at +0x110, whose link is at +0x18:
    // the link's holder at +8 and its id at +0x10 (-1 for none)
    constexpr uintptr_t OwnerLinkComp = 0x110, CompLink = 0x18, LinkHolder = 0x8, LinkId = 0x10;
    constexpr uintptr_t ContactBodyFlags = 0x4c, ContactEntryFlags = 0x8;

    // entity array at +0xe0, count at +0xd8: entry 6 once there are more than six, else entry 0 (main+0x233f99c)
    void* Entity(void* controller) {
        if (!controller) return nullptr;
        const uint32_t count = Field<uint32_t>(controller, 0xd8);
        void** const entities = Field<void**>(controller, 0xe0);
        return count && entities ? entities[count > 6 ? 6 : 0] : nullptr;
    }

    void* Controller(void* actor) { return actor ? At<void* (*)(void*)>(game::CctController)(actor) : nullptr; }

    // copy n floats of a body value from the motion record when its flag is set, else from the body
    void ReadBody(void* body, uintptr_t own, uintptr_t live, uint32_t flag, float* out, size_t n) {
        void* motion = Field<void*>(body, MotionRecord);
        if (motion && (Field<uint32_t>(motion, MotionFlags) & flag)) {
            void* lock = static_cast<char*>(body) + BodyLock;
            At<void (*)(void*)>(game::MutexLock)(lock);
            memcpy(out, static_cast<char*>(motion) + live, n * sizeof(float));
            At<void (*)(void*)>(game::MutexUnlock)(lock);
        } else {
            memcpy(out, static_cast<char*>(body) + own, n * sizeof(float));
        }
    }

    // the water object the controller's wrapper names
    void* Water(void* controller) {
        return controller && Field<void*>(controller, 8) ? At<void* (*)(void*)>(game::WaterOf)(controller) : nullptr;
    }

    // mass of a rigid body entry: the game's mass holder is [entry+0x10]+8
    bool EntityMass(void* entity, float* out) {
        void* holder = entity ? Field<void*>(entity, 0x10) : nullptr;
        void* mass = holder ? Field<void*>(holder, 8) : nullptr;
        if (!mass) return false;
        *out = At<float (*)(void*)>(game::EntityMass)(mass);
        return true;
    }

    // the game's layer mask table: a global holds a pointer to the table's owner, whose +0x18 is the table
    void* LayerTable() {
        void* owner = **At<void***>(game::LayerMaskGlobal);
        return owner ? Field<void*>(owner, 0x18) : nullptr;
    }

    // a cast query of the game's own size, filled in by the game's constructor
    struct Query {
        alignas(16) char data[QuerySize];
        void* get() { return data; }
    };

    // 1.4.3 inlines QueryBuild: a shapeless query, the distance query's vtable, then the distance shape in place
    constexpr uintptr_t QueryDistance = 0xec0, QueryShape = 0x8;

    void Build(void* query, int32_t layer, int32_t sub, float distance) {
        if (game::build != game::Build::V143) {
            At<void (*)(void*, uintptr_t, uint32_t, uint32_t, uint32_t, uintptr_t, float)>(game::QueryBuild)(query, 0, layer, sub, 1, 0, distance);
            return;
        }
        At<void (*)(void*, const void*, uint32_t, int32_t, int32_t, uint32_t, uint32_t)>(game::ShapeInit)(query, nullptr, 0, layer, sub, 1, 0);
        Field<void*>(query, 0) = At<char*>(game::DistanceQuery) + 0x10;
        At<void (*)(void*, float)>(game::DistanceInit)(static_cast<char*>(query) + QueryDistance, distance);
        Field<void*>(query, QueryShape) = Field<void*>(query, QueryDistance + QueryShape);
    }

    // the end of a ShapeInit query, as the game ends its own: QueryFree is for built queries and first releases the
    // distance shape, which a shape query never had
    constexpr uintptr_t QueryStore = 0x170;

    void EndShapeQuery(void* query) {
        if (void* store = Field<void*>(query, QueryStore)) Virtual<void (*)(void*)>(store, 0x10)(store);
        Field<void*>(query, QueryStore) = nullptr;
    }

    // what a cast skips: an actor's collision group and its flag; the game returns it through x8
    struct Group {
        uint32_t id;
        uint8_t flag;
        uint8_t pad[19];
    };
    static_assert(sizeof(Group) == 0x18);

    // the game's getter follows actor+0x228 +0x50 +0x20 +0x10 +8 +0x18 without checking any of them
    bool GroupOf(void* actor, Group* out) {
        static constexpr uintptr_t chain[] = {0x228, 0x50, 0x20, 0x10, 0x8, 0x18};
        void* p = actor;
        for (uintptr_t off : chain)
            p = p ? Field<void*>(p, off) : nullptr;
        if (!p) return false;
        // 1.4.3's getter starts at the end of the chain
        *out = At<Group (*)(void*)>(game::CollisionGroup)(game::build == game::Build::V143 ? p : actor);
        return true;
    }

    // the game indexes the mask table with the filter without a bounds check
    bool FilterValid(uint32_t filter) {
        void* table = LayerTable();
        return table && filter < Field<uint32_t>(table, MaskCount);
    }

    // run a built query; the game moves a query on layer 17 (CustomReceiver) to the player layer first
    bool Cast(void* query, const float* from, const float* to, const Group* ignore, uint32_t filter, float radius) {
        using Fn = uint32_t (*)(const float*, const float*, void*, const Group*, uint32_t, float);
        return At<Fn>(game::Cast)(from, to, query, ignore, filter, radius) & 1;
    }

    // hit records the game writes: entry {record*, flag}; a record starts with its point
    bool FirstHit(void* query, float hit[3]) {
        void* list = Field<void*>(query, QueryHits);
        if (!list) return false;
        const uint32_t count = std::min(Field<uint32_t>(list, HitListCount), Field<uint32_t>(list, HitListCap));
        for (uint32_t i = 0; i < count; i++) {
            const uint32_t at = HitListOffset + i * HitEntryStride;
            if (!(Field<uint32_t>(list, at + 8) & HitEntryFlag)) continue;
            void* record = Field<void*>(list, at);
            memcpy(hit, record, 3 * sizeof(float));
            return true;
        }
        return false;
    }

    // the hit list's first point, or the point the query's hit fraction gives when the list is empty
    void HitPoint(void* query, const float* from, const float* to, float hit[3]) {
        if (FirstHit(query, hit)) return;
        const float f = Field<float>(query, QueryFraction);
        for (int i = 0; i < 3; i++) hit[i] = from[i] + (to[i] - from[i]) * f;
    }

    // the game's walk over one body's contacts, returned by game::ContactCursorInit: an array of 16-byte entries,
    // or a list when linked is set
    struct ContactCursor {
        int32_t index;
        uint8_t pad0[4];
        char* entries;
        int32_t count;
        uint8_t pad1[0xc];
        char* node;
        int32_t stride;   // from an entry to its list links
        uint8_t pad2[4];
        char* end;
        uint8_t pad3[8];
        uint8_t linked;
        uint8_t pad4[7];
    };
    static_assert(sizeof(ContactCursor) == 0x48, "the game's cursor size");
    static_assert(offsetof(ContactCursor, entries) == 0x08 && offsetof(ContactCursor, count) == 0x10, "array form");
    static_assert(offsetof(ContactCursor, node) == 0x20 && offsetof(ContactCursor, end) == 0x30, "list form");
    static_assert(offsetof(ContactCursor, linked) == 0x40, "form flag");
    static_assert(offsetof(ContactCursor, stride) == 0x28, "list stride");

    // the game's step to the next contact (1.4.3 inlines it): past bodies flagged 4 and entries flagged 2, and in
    // the list form past bodies without 0x80
    void Next(ContactCursor& c) {
        if (!c.linked) {
            while (++c.index != c.count) {
                char* e = c.entries + size_t(c.index) * ContactEntryStride;
                if (!(Field<uint8_t>(Field<void*>(e, 0), ContactBodyFlags) & 4) && !(Field<uint8_t>(e, ContactEntryFlags) & 2)) return;
            }
            return;
        }
        for (;;) {
            c.node = Field<char*>(c.node, c.stride + 8) - c.stride;
            if (c.node == c.end) return;
            const uint8_t flags = Field<uint8_t>(Field<void*>(c.node, 0), ContactBodyFlags);
            if (!(flags & 4) && !(Field<uint8_t>(c.node, ContactEntryFlags) & 2) && (flags & 0x80)) return;
        }
    }

    // the actor on the other end of a contact entry: the game's owner, then the owner's link, resolved under the
    // link holder's lock
    void* OtherActor(void* entry) {
        void* owner = At<void* (*)(void*)>(game::ContactOwner)(entry);
        void* comp = owner ? Field<void*>(owner, OwnerLinkComp) : nullptr;
        if (!comp) return nullptr;
        char* link = static_cast<char*>(comp) + CompLink;
        void* holder = Field<void*>(link, LinkHolder);
        if (!holder || Field<int32_t>(link, LinkId) == -1) return nullptr;
        At<void (*)(void*)>(game::MutexLock)(holder);
        void* actor = At<void* (*)(void*)>(game::LinkTarget)(link);
        At<void (*)(void*)>(game::MutexUnlock)(holder);
        return actor;
    }

    void VisitBody(void* body, kc_actor_contact_fn fn, void* user) {
        if (!body) return;
        ContactCursor cursor = At<ContactCursor (*)(void*)>(game::ContactCursorInit)(body);
        for (;;) {
            char* entry;
            if (cursor.linked) {
                if (cursor.node == cursor.end) return;
                entry = cursor.node;
            } else {
                if (cursor.index >= cursor.count) return;
                entry = cursor.entries + size_t(cursor.index) * ContactEntryStride;
            }
            kc_actor_contact contact;
            contact.other_body = Field<void*>(entry, 0);
            contact.other = OtherActor(entry);
            contact.body_flags = contact.other_body ? Field<uint16_t>(contact.other_body, ContactBodyFlags) : 0;
            contact.entry_flags = Field<uint8_t>(entry, ContactEntryFlags);
            fn(&contact, user);
            Next(cursor);
        }
    }
}
}

using kc::At;
using kc::Field;
namespace game = kc::game;

void* kc_body(void* actor) {
    if (!actor) return nullptr;
    if (void* body = At<void* (*)(void*)>(game::CctBody)(actor)) return body;
    // a prop has no character body; its first named body is its own
    void* physics = At<void* (*)(void*)>(game::PhysicsComponent)(actor);
    void** const table = physics ? Field<void**>(physics, kc::BodyTable) : nullptr;
    if (!table || Field<int32_t>(physics, kc::BodyCount) < 1 || !table[0]) return nullptr;
    return Field<void*>(table[0], kc::EntryBody);
}

bool kc_body_velocity(void* actor, float out[3]) {
    void* c = kc::Controller(actor);
    if (!c || !Field<void*>(c, 8)) return kc_body_linear_velocity(actor, out);
    if (!out) return false;
    At<void (*)(void*, float*)>(game::ControllerVelocity)(c, out);
    return true;
}

bool kc_body_angular_velocity(void* actor, float out[3]) {
    void* body = kc_body(actor);
    if (!body || !out) return false;
    void* motion = Field<void*>(body, kc::MotionRecord);
    char* src = motion && (Field<uint32_t>(motion, kc::MotionFlags) & kc::MotionAngularLive)
                    ? static_cast<char*>(motion) + kc::MotionAngular
                    : static_cast<char*>(body) + kc::BodyAngular;
    out[0] = Field<float>(src, 0);
    out[1] = Field<float>(src, 4);
    out[2] = Field<float>(src, 8);
    return true;
}

bool kc_body_matrix(void* actor, float out[12]) {
    void* body = kc_body(actor);
    if (!body || !out) return false;
    kc::ReadBody(body, kc::BodyMatrix, kc::MotionMatrix, kc::MotionMatrixLive, out, 12);
    return true;
}

bool kc_body_linear_velocity(void* actor, float out[3]) {
    void* body = kc_body(actor);
    if (!body || !out) return false;
    kc::ReadBody(body, kc::BodyLinear, kc::MotionLinear, kc::MotionLinearLive, out, 3);
    return true;
}

bool kc_controller_matrix(void* actor, float out[12]) {
    void* c = kc::Controller(actor);
    void* node = c ? Field<void*>(c, kc::ControllerNode) : nullptr;
    if (!node || !out) return false;
    using Fn = const float* (*)(void*);
    const float* m = reinterpret_cast<Fn>((*static_cast<void***>(node))[kc::NodeMatrixVt / 8])(node);
    if (!m) return false;
    memcpy(out, m, 12 * sizeof(float));
    return true;
}

bool kc_controller_turn_to(void* actor, const float target[3], float rate) {
    void* c = kc::Controller(actor);
    void* node = c ? Field<void*>(c, kc::ControllerNode) : nullptr;
    if (!node || !target || !(rate >= 0.0f)) return false;
    void** const vt = *static_cast<void***>(node);
    const float* m = reinterpret_cast<const float* (*)(void*)>(vt[kc::NodeMatrixVt / 8])(node);
    if (!m) return false;
    const float dx = target[0] - m[3], dz = target[2] - m[11];
    if (dx * dx + dz * dz < 1e-6f) return true;
    // the facing is the matrix's z axis, as ExecutePhysicsCctRotateToTarget reads it
    const float face = std::atan2(m[2], m[10]);
    float turn = std::atan2(dx, dz) - face;
    if (turn > kc::Pi) turn -= 2 * kc::Pi;
    if (turn < -kc::Pi) turn += 2 * kc::Pi;
    const float step = rate * kc::Radians * kc_delta() / 30.0f;
    const bool facing = std::fabs(turn) <= step;
    const float yaw = facing ? face + turn : face + std::copysign(step, turn);
    const float dir[3] = {std::sin(yaw), 0.0f, std::cos(yaw)};
    reinterpret_cast<void (*)(void*, const float*)>(vt[kc::NodeFrontVt / 8])(node, dir);
    return facing;
}

bool kc_body_velocity_set(void* actor, const float vel[3]) {
    void* body = kc_body(actor);
    if (!body || !vel) return false;
    At<void (*)(void*, const float*, uint32_t)>(game::BodySetVelocity)(body, vel, 0);
    return true;
}

bool kc_body_angular_velocity_set(void* actor, const float vel[3]) {
    void* body = kc_body(actor);
    if (!body || !vel) return false;
    At<void (*)(void*, const float*, uint32_t)>(game::BodySetAngularVelocity)(body, vel, 0);
    return true;
}

bool kc_body_impulse(void* actor, const float impulse[3]) {
    if (!impulse) return false;
    void* entity = kc::Entity(kc::Controller(actor));
    void* holder = entity ? Field<void*>(entity, 0x10) : nullptr;
    if (holder && Field<void*>(holder, 8)) {
        At<void (*)(void*, const float*)>(game::EntityImpulse)(entity, impulse);
        return true;
    }
    void* body = kc_body(actor);
    if (!body) return false;
    At<void (*)(void*, const float*)>(game::BodyImpulse)(body, impulse);
    return true;
}

bool kc_body_mass(void* actor, float* out) {
    if (!out) return false;
    if (kc::EntityMass(kc::Entity(kc::Controller(actor)), out)) return true;
    void* body = kc_body(actor);
    if (!body) return false;
    kc::ReadBody(body, kc::BodyMass, kc::MotionMass, kc::MotionMassLive, out, 1);
    return true;
}

bool kc_body_mass_set(void* actor, int32_t alias, int32_t priority, float scale) {
    void* physics = actor ? At<void* (*)(void*)>(game::PhysicsObject)(actor) : nullptr;
    if (!physics) return false;
    At<void (*)(void*, int32_t, int32_t, float)>(game::BodyMassSet)(physics, alias, priority, scale);
    return true;
}

bool kc_body_gravity_set(void* actor, float scale) {
    void* c = kc::Controller(actor);
    if (!c || !Field<void*>(c, 8)) return false;
    At<void (*)(void*, float)>(game::GravityScaleSet)(c, scale);
    return true;
}

bool kc_body_motion_set(void* actor, int32_t mode) {
    void* body = kc_body(actor);
    if (!body || (mode != 1 && mode != 2)) return false;
    At<void (*)(void*, int32_t)>(game::BodyMotion)(body, mode);
    return true;
}

int32_t kc_body_layer(void* actor) {
    void* body = kc_body(actor);
    void* live = body ? Field<void*>(body, kc::BodyEntity) : nullptr;
    return live ? int32_t(Field<uint32_t>(live, kc::EntityLayer) & kc::LayerBits) : -1;
}

bool kc_body_layer_set(void* actor, int32_t layer) {
    void* body = kc_body(actor);
    if (!body || layer < 0 || layer >= KC_LAYER_COUNT) return false;
    At<void (*)(void*, uint32_t)>(game::BodyLayerSet)(body, uint32_t(layer));
    return true;
}

bool kc_layer_mask(int32_t index, uint32_t* out) {
    void* table = kc::LayerTable();
    if (!table || !out || index < 0) return false;
    if (uint32_t(index) >= Field<uint32_t>(table, kc::MaskCount)) return false;
    const uint32_t* masks = Field<const uint32_t*>(table, kc::MaskArray);
    if (!masks) return false;
    *out = masks[index];
    return true;
}

bool kc_body_mask_set(void* actor, uint32_t mask) {
    void* body = kc_body(actor);
    if (!body) return false;
    At<void (*)(void*, uint32_t)>(game::BodyMaskSet)(body, mask);
    return true;
}

bool kc_body_mask_index_set(void* actor, int32_t index) {
    uint32_t mask;
    void* body = kc_body(actor);
    if (!body || !kc_layer_mask(index, &mask)) return false;
    At<void (*)(void*, uint32_t)>(game::BodyMaskIndexSet)(body, uint32_t(index));
    return true;
}

bool kc_raycast(const float from[3], const float to[3], int32_t layer, void* ignore, uint32_t filter, float* fraction) {
    return kc_sweep(from, to, kc::RayDistance, layer, ignore, filter, fraction);
}

bool kc_sweep(const float from[3], const float to[3], float radius, int32_t layer, void* ignore, uint32_t filter, float* fraction) {
    if (!from || !to || layer < 0 || layer >= KC_LAYER_COUNT || !kc::FilterValid(filter)) return false;
    kc::Group group;
    const bool skip = ignore && kc::GroupOf(ignore, &group);
    kc::Query query;
    kc::Build(query.get(), layer, 0, radius);
    Field<uint16_t>(query.get(), kc::QueryFlags) |= kc::RayFlag;
    const bool hit = kc::Cast(query.get(), from, to, skip ? &group : nullptr, filter, radius);
    if (hit && fraction) *fraction = Field<float>(query.get(), kc::QueryFraction);
    At<void (*)(void*)>(game::QueryFree)(query.get());
    return hit;
}

bool kc_shape_cast_custom(const float from[3], const float to[3], const void* shape, float radius, int32_t layer, int32_t sub_layer, float hit[3]) {
    if (!from || !to || !shape || !hit || layer < 0 || layer >= KC_LAYER_COUNT || sub_layer < 0 || sub_layer >= KC_LAYER_COUNT) return false;
    kc::Query query;
    // the game passes the radius's bits in an integer register
    uint32_t bits;
    memcpy(&bits, &radius, sizeof(bits));
    At<void (*)(void*, const void*, uint32_t, int32_t, int32_t, uint32_t, uint32_t)>(game::ShapeInit)(
        query.get(), shape, bits, layer, sub_layer, 0, 0);
    const bool found = kc::Cast(query.get(), from, to, nullptr, kc::HitAll, radius);
    if (found) kc::HitPoint(query.get(), from, to, hit);
    kc::EndShapeQuery(query.get());
    return found;
}

bool kc_shape_cast(const float from[3], const float to[3], float radius, int32_t layer, int32_t sub_layer, float hit[3]) {
    if (!from || !to || !hit || layer < 0 || layer >= KC_LAYER_COUNT || sub_layer < 0 || sub_layer >= KC_LAYER_COUNT) return false;
    kc::Query query;
    kc::Build(query.get(), layer, sub_layer, radius);
    const bool found = kc::Cast(query.get(), from, to, nullptr, kc::HitAll, radius);
    if (found) kc::HitPoint(query.get(), from, to, hit);
    At<void (*)(void*)>(game::QueryFree)(query.get());
    return found;
}

bool kc_cct_state(void* actor, kc_cct_status* out) {
    void* c = kc::Controller(actor);
    void* node = c ? Field<void*>(c, kc::ControllerNode) : nullptr;
    if (!out || !node) return false;
    void* ctx = Field<void*>(node, kc::NodeContext);
    void* inner = Field<void*>(ctx, kc::ContextInner);
    out->ground_body = Field<void*>(inner ? inner : ctx, kc::GroundBody);
    At<void (*)(void*, float*)>(game::ControllerVelocity)(c, out->velocity);
    void* water = kc::Water(c);
    out->in_water = water && (Field<uint8_t>(water, kc::WaterState) & 1);
    return true;
}

bool kc_water_depth(void* actor, float* out) {
    void* c = kc::Controller(actor);
    if (!out || !c || !Field<void*>(c, kc::ControllerNode)) return false;
    void* water = kc::Water(c);
    if (!water || !(Field<uint8_t>(water, kc::WaterState) & 1) || !Field<uint8_t>(water, kc::WaterDepthValid)) return false;
    *out = Field<float>(water, kc::WaterDepth);
    return true;
}

bool kc_ragdoll(void* actor, bool on, const char* param) {
    void* comp = actor ? At<void* (*)(void*)>(game::RagdollOf)(actor) : nullptr;
    if (!comp) return false;
    if (!on) {
        At<void (*)(void*)>(game::RagdollEnd)(comp);
        At<void (*)(void*, uint32_t)>(game::RagdollSetState)(comp, 0);
        return true;
    }
    if (!param) return false;
    alignas(8) char request[0x40] = {};
    Field<const char*>(request, 0x00) = "";
    Field<const char*>(request, 0x08) = "";
    Field<const char*>(request, 0x10) = param;
    Field<float>(request, 0x18) = 1.0f;
    Field<int64_t>(request, 0x28) = -1;
    Field<uint8_t>(request, 0x30) = Field<uint8_t>(comp, 0x04);
    Field<uint8_t>(request, 0x31) = 0;
    Field<uint8_t>(request, 0x32) = 1;
    Field<uint8_t>(request, 0x35) = 1;
    At<void (*)(void*, const void*)>(game::RagdollStart)(comp, request);
    return true;
}

bool kc_buoyancy(void* actor, bool enable, bool keep_calculating) {
    void* water = kc::Water(kc::Controller(actor));
    if (!water) return false;
    Field<uint8_t>(water, kc::WaterEnable) = enable;
    Field<uint8_t>(water, kc::WaterKeep) = keep_calculating;
    return true;
}

bool kc_rail_move(void* body, const float next[12]) {
    if (!body || !next) return false;
    if (game::build == game::Build::V143) {
        // 1.4.3 splits the move: the velocities that reach next in one frame, then setting them
        float velocity[3], angular[3];
        At<void (*)(void*, float*, float*, const float*)>(game::RailMove)(body, velocity, angular, next);
        At<void (*)(void*, const float*, const float*, uint32_t)>(game::RailMoveApply)(body, velocity, angular, 0);
    } else {
        At<void (*)(void*, const float*)>(game::RailMove)(body, next);
    }
    return true;
}

bool kc_actor_contacts(void* actor, kc_actor_contact_fn fn, void* user) {
    void* physics = actor ? At<void* (*)(void*)>(game::PhysicsComponent)(actor) : nullptr;
    if (!physics || !fn) return false;
    // the game walks contacts on rigid bodies only; a character controller's body keeps no entries of that kind
    void** const table = Field<void**>(physics, kc::BodyTable);
    const int32_t named = table ? Field<int32_t>(physics, kc::BodyCount) : 0;
    for (int32_t i = 0; i < named; i++)
        kc::VisitBody(table[i] ? Field<void*>(table[i], kc::EntryBody) : nullptr, fn, user);
    return true;
}
