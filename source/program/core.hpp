#pragma once

#include <climits>
#include <cstddef>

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

    // an empty ActorLink: filled from an actor by game::ActorLinkSet, ended by game::ActorLinkRelease
    constexpr size_t ActorLinkSize = 0x20;
    inline void InitActorLink(void* link) {
        *static_cast<void**>(link) = At<char*>(game::ActorLinkVt) + 0x10;
        Field<int32_t>(link, 0x10) = -1;
        Field<uint8_t>(link, 0x14) = 1;
    }

    constexpr size_t MaxPlugins = 16;
    constexpr int CoreOrder = INT_MIN;
    extern const kc_plugin core;

    bool Closed();
    void Close();

    int AddFunc(const kc_plugin* p, uintptr_t offset, int order, void* fn, void** orig);
    int AddInline(const kc_plugin* p, uintptr_t offset, int order, kc_regs_fn fn, void* user);
    int AddBranch(const kc_plugin* p, uintptr_t offset, kc_branch_fn fn, void* user);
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

    template <typename Fn, size_t N> struct Callbacks {
        struct Entry {
            Fn fn;
            void* user;
            int order;
        };
        Entry at[N];
        size_t count;

        int Add(int order, Fn fn, void* user) {
            if (!fn) return KC_EARGS;
            if (count == N) return KC_EFULL;
            size_t i = count++;
            for (; i > 0 && at[i - 1].order > order; i--) at[i] = at[i - 1];
            at[i] = {fn, user, order};
            return KC_OK;
        }

        template <typename... A> void Run(A... a) const {
            for (size_t i = 0; i < count; i++) at[i].fn(a..., at[i].user);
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
    constexpr size_t ConfigSize = 0x2000, MaxConfigKeys = 64;
    bool FilesReady();
    // a count that goes up with every config write
    uint32_t ConfigWrites();
    bool ReadConfig(const kc_plugin* p, char (&text)[ConfigSize]);
    bool ConfigFloat(const char* text, const char* key, float* out);
    // keys set in one write of the file
    bool SetConfig(kc_plugin* p, const char* const* keys, const char* const* values, size_t count);
    int OnEmit(const kc_plugin* p, bool sound, kc_emit_fn fn, void* user);

    // the game's text object (0x18 bytes): UTF-16 data, its length in units, and aux (-1 when the game initialises it)
    struct Text {
        const uint16_t* data;
        uint32_t length;
        uint64_t aux;
    };
    static_assert(sizeof(Text) == 0x18);
}
