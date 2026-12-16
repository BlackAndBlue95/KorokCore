#include "core.hpp"

using kc::At;
using kc::Field;
namespace game = kc::game;

namespace kc {
namespace {
    constexpr uint32_t RupeeRootHash = 0x060890b0;
    constexpr uint32_t CurrentRupeeHash = 0xc995bbb8;
    constexpr uint32_t ContentTag = 0x4290322e;
    constexpr uint32_t ElementCountHash = 0x22344481;
    constexpr uint32_t NameHash = 0x25efa387;
    constexpr uint32_t LifeHash = 0x0355c603;
    constexpr uint32_t EquipIndexHash = 0x90b81999;
    constexpr uint32_t SaleHash = 0x1adbe264;
    constexpr uint32_t ArrowCategory = 2;
    constexpr uint32_t ShopReason = 9;
    constexpr uintptr_t ShopGoodsCount = 0x20;
    constexpr uintptr_t ShopGoods = 0x28;
    constexpr size_t ShopGoodSize = 0xc0;
    constexpr uintptr_t GoodPayCount = 0x90;
    constexpr uintptr_t GoodPays = 0x98;
    constexpr size_t PaySize = 0x58;
    constexpr uintptr_t PayLength = 8;
    constexpr uintptr_t PayAmount = 0x50;

    // the game's lookup key for a value: a pointer, an int and a flag byte, 0x10 bytes
    struct GameRef {
        void* ptr;
        int32_t index;
        uint8_t flag;
    };

    void* Manager() { return *At<void**>(game::GameDataMgr); }
    void* Pouch() { return *At<void**>(game::Pouch); }

    GameRef Ref(void* gmd) {
        GameRef r = {};
        At<void (*)(void*, GameRef*, uint32_t)>(game::StructFind)(gmd, &r, RupeeRootHash);
        return r;
    }

    // the 16-byte reference to one category's list in the pouch manager
    void* Category(void* pouch, uint32_t category) { return At<void* (*)(void*, uint32_t)>(game::PouchCategory)(pouch, category); }

    bool GetS32(void* gmd, int32_t* out, const GameRef* ref, uint32_t hash) {
        return At<bool (*)(void*, int32_t*, const GameRef*, uint32_t)>(game::StructGetInt)(gmd, out, ref, hash);
    }

    bool Element(void* gmd, GameRef* out, void* category, uint32_t index) {
        return At<bool (*)(void*, GameRef*, void*, uint32_t, uint32_t)>(game::StructElement)(gmd, out, category, ContentTag, index);
    }

    bool Shop(void* actor, void** comp) {
        *comp = actor ? At<void* (*)(void*)>(game::ShopComp)(actor) : nullptr;
        return *comp != nullptr;
    }

    bool GoodNamed(void* good, const char* name) {
        const char* n = name;
        return At<bool (*)(void*, const char* const*)>(game::ShopGoodName)(good, &n);
    }

    void* FindGood(void* comp, const char* name) {
        const uint32_t goods = Field<uint32_t>(comp, ShopGoodsCount);
        char* list = Field<char*>(comp, ShopGoods);
        for (uint32_t g = 0; g < goods; ++g)
            if (GoodNamed(list + g * ShopGoodSize, name)) return list + g * ShopGoodSize;
        return nullptr;
    }
}
}

bool kc_rupees_get(int32_t* out) {
    void* gmd = kc::Manager();
    if (!gmd || !out) return false;
    kc::GameRef r = kc::Ref(gmd);
    return kc::GetS32(gmd, out, &r, kc::CurrentRupeeHash);
}

bool kc_rupees_set(int32_t value) {
    void* gmd = kc::Manager();
    if (!gmd) return false;
    kc::GameRef r = kc::Ref(gmd);
    At<void (*)(void*, uint32_t, kc::GameRef*, uint32_t)>(kc::game::StructSetInt)(gmd, static_cast<uint32_t>(value), &r, kc::CurrentRupeeHash);
    return true;
}

bool kc_rupees_add(int32_t delta) {
    void* gmd = kc::Manager();
    if (!gmd) return false;
    kc::GameRef r = kc::Ref(gmd);
    At<void (*)(void*, uint32_t, kc::GameRef*, uint32_t)>(kc::game::StructAddInt)(gmd, static_cast<uint32_t>(delta), &r, kc::CurrentRupeeHash);
    return true;
}

int32_t kc_pouch_each(uint32_t category, kc_pouch_fn fn, void* user) {
    void* gmd = kc::Manager();
    void* pouch = kc::Pouch();
    if (!gmd || !pouch || !fn) return 0;
    void* list = kc::Category(pouch, category);
    // the game gives some category numbers another category's list; that list is visited under its own number only
    for (uint32_t c = 0; c < category; ++c)
        if (kc::Category(pouch, c) == list) return 0;
    int32_t total = 0;
    if (!At<bool (*)(void*, int32_t*, void*, uint32_t)>(kc::game::StructMemberCount)(gmd, &total, list, kc::ContentTag) || total < 1) return 0;
    int32_t selected = -1;
    kc::GetS32(gmd, &selected, static_cast<kc::GameRef*>(list), kc::EquipIndexHash);
    int32_t visited = 0;
    for (int32_t i = 0; i < total; ++i) {
        kc::GameRef elem = {};
        if (!kc::Element(gmd, &elem, list, static_cast<uint32_t>(i))) continue;
        const char* name = "";
        const char* text = nullptr;
        if (At<bool (*)(void*, const char**, kc::GameRef*, uint32_t)>(kc::game::StructGetStringElem)(gmd, &text, &elem, kc::NameHash) && text) name = text;
        int32_t count = 0;
        At<bool (*)(void*, int32_t*, kc::GameRef*, uint32_t)>(kc::game::StructGetIntElem)(gmd, &count, &elem, kc::ElementCountHash);
        int32_t durability = -1;
        int32_t life = 0;
        if (kc::GetS32(gmd, &life, &elem, kc::LifeHash)) durability = life;
        fn(name, i, count, durability, i == selected, user);
        ++visited;
    }
    return visited;
}

bool kc_pouch_active(int32_t* category, int32_t* index) {
    void* pouch = kc::Pouch();
    if (!pouch || !category || !index) return false;
    At<void (*)(void*, int32_t*, int32_t*)>(kc::game::PouchActive)(pouch, category, index);
    return true;
}

int32_t kc_arrow_count(void) {
    void* gmd = kc::Manager();
    void* pouch = kc::Pouch();
    if (!gmd || !pouch) return 0;
    void* arrows = kc::Category(pouch, kc::ArrowCategory);
    int32_t selected = -1;
    if (!kc::GetS32(gmd, &selected, static_cast<kc::GameRef*>(arrows), kc::EquipIndexHash) || selected < 0) return 0;
    kc::GameRef content = {};
    if (!At<bool (*)(void*, kc::GameRef*, void*, uint32_t)>(kc::game::StructChild)(gmd, &content, arrows, kc::ContentTag)) return 0;
    int32_t count = 0;
    if (!At<bool (*)(void*, int32_t*, kc::GameRef*, uint32_t)>(kc::game::StructGetIntElem)(gmd, &count, &content, kc::ElementCountHash)) return 0;
    return count;
}

bool kc_durability_set(uint32_t category, int32_t index, int32_t value) {
    void* gmd = kc::Manager();
    void* pouch = kc::Pouch();
    if (!gmd || !pouch || index < 0) return false;
    void* list = kc::Category(pouch, category);
    kc::GameRef elem = {};
    if (!kc::Element(gmd, &elem, list, static_cast<uint32_t>(index))) return false;
    At<void (*)(void*, uint32_t, kc::GameRef*, uint32_t)>(kc::game::StructSetInt)(gmd, static_cast<uint32_t>(value), &elem, kc::LifeHash);
    // the selected element mirrors the weapon in hand, which writes its own life back every frame
    int32_t selected = -1;
    const char* name = nullptr;
    if (kc::GetS32(gmd, &selected, static_cast<kc::GameRef*>(list), kc::EquipIndexHash) && selected == index &&
        At<bool (*)(void*, const char**, kc::GameRef*, uint32_t)>(kc::game::StructGetStringElem)(gmd, &name, &elem, kc::NameHash) && name)
        kc::SetHeldLife(name, value);
    return true;
}

bool kc_shop_price(void* shop, const char* name, int32_t* out) {
    void* comp = nullptr;
    if (!name || !out || !kc::Shop(shop, &comp)) return false;
    void* good = kc::FindGood(comp, name);
    if (!good) return false;
    *out = At<int32_t (*)(void*)>(kc::game::ShopPrice)(good);
    return true;
}

bool kc_shop_buy(void* shop, const char* name, int32_t count) {
    void* comp = nullptr;
    void* gmd = kc::Manager();
    void* pouch = kc::Pouch();
    if (!name || count < 1 || !gmd || !pouch || !kc::Shop(shop, &comp)) return false;
    int32_t sale = 1;
    if (!At<bool (*)(void*, int32_t*, uint32_t)>(kc::game::GameFlagS32)(gmd, &sale, kc::SaleHash)) return false;

    void* good = kc::FindGood(comp, name);
    if (!good) return false;
    const int64_t price = int64_t(At<int32_t (*)(void*)>(kc::game::ShopPrice)(good)) * count;
    int32_t rupees = 0;
    if (price > 0 && (!kc_rupees_get(&rupees) || rupees < price)) return false;

    // every payment is checked before any is taken, so a purchase the player cannot make takes nothing
    using CanRemove = bool (*)(void*, const char* const*, int32_t, bool, bool);
    using Remove = void (*)(void*, const char* const*, int32_t, bool, int32_t, bool);
    const uint32_t pays = Field<uint32_t>(good, kc::GoodPayCount);
    for (int take = 0; take < 2; ++take) {
        char* pay = Field<char*>(good, kc::GoodPays);
        for (uint32_t p = 0; p < pays; ++p, pay += kc::PaySize) {
            char* text = Field<char*>(pay, 0);
            const int32_t length = Field<int32_t>(pay, kc::PayLength);
            if (text && length > 0) text[length - 1] = 0;
            const int32_t amount = static_cast<int32_t>(static_cast<uint32_t>(sale) * static_cast<uint32_t>(count) * Field<uint32_t>(pay, kc::PayAmount));
            const auto* ref = reinterpret_cast<const char* const*>(pay);
            if (!take && !At<CanRemove>(game::PouchCanRemove)(pouch, ref, amount, false, true)) return false;
            if (take) At<Remove>(game::PouchRemove)(pouch, ref, amount, true, kc::ShopReason, false);
        }
    }
    if (price > 0) kc_rupees_set(rupees - static_cast<int32_t>(price));
    return true;
}
