#pragma once

#include <atomic>
#include <climits>
#include <cstddef>
#include <cstring>
#include <new>

#define KC_API __attribute__((visibility("protected")))
#include <kc.h>

#include "lib.hpp"
#include "game.hpp"

struct kc_plugin {
    const char* name;
    uint32_t index;
    const char* file;    // the NRO it registered from, or NULL
};

namespace kc {
    template <typename T> T At(uintptr_t offset) { return reinterpret_cast<T>(exl::util::modules::GetTargetOffset(offset)); }
    template <typename T> T& Field(void* base, uintptr_t offset) { return *reinterpret_cast<T*>(static_cast<char*>(base) + offset); }
    // the object a game global points to
    inline void* Global(uintptr_t offset) { return *At<void**>(offset); }

    // a hook function and its next pointer as On() takes them
    template <typename F> void* Fn(F f) { return reinterpret_cast<void*>(f); }
    template <typename F> void** Next(F* f) { return reinterpret_cast<void**>(f); }

    // the function at a vtable offset of object
    template <typename F> F Virtual(void* object, uintptr_t slot) { return reinterpret_cast<F>((*static_cast<void***>(object))[slot / 8]); }

    // the game's typed lookup: slot 0 of the object, given the key its type's getter builds once. 1.2.1 calls getters
    // that do this; 1.4.3 inlines them, so KC does it there
    inline void* Typed(void* object, uintptr_t keyOf) {
        return object ? Virtual<void* (*)(void*, void*)>(object, 0)(object, At<void* (*)()>(keyOf)()) : nullptr;
    }
    // a scene system by index, untyped (1.4.3)
    inline void* SceneSystem(void* scene, uint32_t index) {
        return scene ? At<void* (*)(void*, uint32_t)>(game::SceneSystemAt)(scene, index) : nullptr;
    }

    // an empty ActorLink: filled from an actor by game::ActorLinkSet, ended by game::ActorLinkRelease
    constexpr size_t ActorLinkSize = 0x20;
    inline void InitActorLink(void* link) {
        *static_cast<void**>(link) = At<char*>(game::ActorLinkVt) + 0x10;
        Field<int32_t>(link, 0x10) = -1;
        Field<uint8_t>(link, 0x14) = 1;
    }

    constexpr size_t MaxPlugins = 64;
    constexpr int CoreOrder = INT_MIN;
    extern const kc_plugin core;

    bool Closed();
    void Close();

    int AddFunc(const kc_plugin* p, uintptr_t offset, int order, void* fn, void** orig);
    int AddInline(const kc_plugin* p, uintptr_t offset, int order, kc_regs_fn fn, void* user);
    int AddBranch(const kc_plugin* p, uintptr_t offset, kc_branch_fn fn, void* user);
    // 1.4.3 runs some hooked virtual functions inline behind a compare of the object's slot: pair is that compare's
    // branch and where a mismatch goes, and the branch always goes there, through the hooked slot
    int ForceSlotCall(const uintptr_t (&pair)[2]);
    void ArmHooks();
    void CountHooks(const kc_plugin* p, size_t (&n)[3]);
    void CountSites(size_t (&n)[3], size_t (&of)[3]);

    template <typename List, typename Fn> int On(const kc_plugin* p, List& list, int order, Fn fn, void* user) {
        if (!p || !fn) return KC_EARGS;
        if (Closed()) return KC_ECLOSED;
        return list.Add(order, fn, user);
    }

    // the same, and the first one in the list hooks the game function at offset
    template <typename List, typename Fn> int On(const kc_plugin* p, List& list, int order, Fn fn, void* user, uintptr_t offset, void* hook, void** next) {
        int r = On(p, list, order, fn, user);
        if (r == KC_OK && list.count == 1 && (r = AddFunc(&core, offset, CoreOrder, hook, next)) != KC_OK) list.count = 0;
        return r;
    }

    // registration records, handed out on the registering thread and never given back: a block of our own, then the
    // game's heap. Null once the heap says no
    void* Keep(size_t size, size_t align);
    void CountKept(size_t& bytes, size_t& blocks);
    // the game's own heap, once plugins start loading; null before, or when it has no room
    void* GameAlloc(size_t align, size_t size);
    void GameFree(void* p);

    // a T of its own in the store, value-initialised; null once the store is full
    template <typename T> T* Make() {
        static_assert(alignof(T) <= 16);
        void* at = Keep(sizeof(T), alignof(T));
        return at ? new (at) T() : nullptr;
    }

    // sorted by order when entries have one (equal orders in the order they came), else in the order added. One thread
    // adds, before registration closes; a reader on another thread meanwhile sees the old list or the new, never half
    // an entry
    template <typename T> struct List {
        std::atomic<T*> at{nullptr};
        std::atomic<uint32_t> count{0};
        uint32_t room = 0;

        int Add(const T& e) {
            const uint32_t n = count.load(std::memory_order_relaxed);
            T* old = at.load(std::memory_order_relaxed);
            uint32_t i = n;
            if constexpr (requires { e.order; })
                while (i > 0 && old[i - 1].order > e.order) i--;
            if (i == n && n < room) {
                old[n] = e;
                count.store(n + 1, std::memory_order_release);
                return KC_OK;
            }
            // anywhere but the end goes into a new copy, so a reader never meets an entry being moved
            const uint32_t grown = n < room ? room : room ? room * 2 : 1;
            T* fresh = static_cast<T*>(Keep(grown * sizeof(T), alignof(T)));
            if (!fresh) return KC_EFULL;
            for (uint32_t k = 0; k < i; k++) fresh[k] = old[k];
            fresh[i] = e;
            for (uint32_t k = i; k < n; k++) fresh[k + 1] = old[k];
            at.store(fresh, std::memory_order_release);
            room = grown;
            count.store(n + 1, std::memory_order_release);
            return KC_OK;
        }

        // Size() first: its acquire makes the entries it counts visible
        uint32_t Size() const { return count.load(std::memory_order_acquire); }
        const T* Items() const { return at.load(std::memory_order_acquire); }
    };

    template <typename Fn> struct Callback {
        Fn fn;
        void* user;
        int order;
    };

    template <typename Fn> struct Callbacks : List<Callback<Fn>> {
        int Add(int order, Fn fn, void* user) { return fn ? List<Callback<Fn>>::Add({fn, user, order}) : KC_EARGS; }

        template <typename... A> void Run(A... a) const {
            const uint32_t n = this->Size();
            const Callback<Fn>* e = this->Items();
            for (uint32_t i = 0; i < n; i++) e[i].fn(a..., e[i].user);
        }

        // stops at the first that returns false, and says whether one did
        template <typename... A> bool RunWhile(A... a) const {
            const uint32_t n = this->Size();
            const Callback<Fn>* e = this->Items();
            for (uint32_t i = 0; i < n; i++)
                if (!e[i].fn(a..., e[i].user)) return false;
            return true;
        }
    };

    void StartModule();
    void StartPlugins();
    // the NRO whose kc_plugin_main is running, or NULL
    void PluginsFrom(const char* file);
    // an NRO's settings page; its load toggle is KorokCore's setting of the file name
    bool AddPluginPage(const char* file, const char* title);
    enum class PluginState : uint8_t { Running, Off, Failed };
    void PluginReport(const char* file, PluginState state, const char* text);
    void CloseSettings();
    void** Modules(uint32_t* count);

    void RunInit();
    void RunModuleReady(uint32_t index);
    void RunFrame();
    void StartSites();
    void RunTasks();
    void StartInput();
    void ClaimCoreButtons(uint32_t mask);
    void StartCamera();
    void StartEvents();
    void StartPlayer();
    int HookLifecycle();
    void StartSaves();
    void RestoreSaved(bool fresh);
    void SeenPlayer(void* actor);
    void ForgetActor(void* actor);
    bool SetHeldLife(const char* name, int32_t value);
    bool SetLifeCounters(void* actor, int32_t life);
    void TickWorldFlags();
    int OnScene(kc_scene_fn fn, void* user);
    void StartVersion();
    bool BuildOk();
    void StartFiles();
    void AppendLog(const char* text, size_t size);
    constexpr size_t MaxConfigKeys = 64;
    bool FilesReady();
    // a count that goes up with every config write
    uint32_t ConfigWrites();
    // the plugin's config text, NUL-terminated, in the game's heap for GameFree; null when it has none, or when the
    // file is there but could not be read, which failed says
    char* ReadConfig(const kc_plugin* p, bool* failed = nullptr);
    bool ConfigFloat(const char* text, const char* key, float* out);
    // keys set in one write of the file
    bool SetConfig(kc_plugin* p, const char* const* keys, const char* const* values, size_t count);
    int OnEmit(const kc_plugin* p, bool sound, kc_emit_fn fn, void* user);

    // a sead string as the game passes it: buffer pointer, then the buffer's capacity in bytes
    struct Str {
        char* ptr;
        int32_t capacity;
    };

    // text into a string's buffer, cut to fit, as the game's own copy does
    inline void CopyTo(Str& s, const char* text) {
        if (!s.ptr || s.capacity <= 0 || s.ptr == text) return;
        const size_t n = text ? strnlen(text, size_t(s.capacity - 1)) : 0;
        if (n) memcpy(s.ptr, text, n);
        s.ptr[n] = 0;
    }

    // the game's text object (0x18 bytes): UTF-16 data, its length in units, and aux (-1 when the game initialises it)
    struct Text {
        const uint16_t* data;
        uint32_t length;
        uint64_t aux;
    };
    static_assert(sizeof(Text) == 0x18);
}
