#include <atomic>
#include <cstddef>
#include <cstring>

#include "core.hpp"

namespace kc {
namespace {
    // korokcore.sav: magic, version, section count, then for each section its name length, data size, name and data,
    // the name and the data each padded to 4 bytes
    constexpr uint32_t Magic = 0x5653434b;   // "KCSV"
    constexpr uint32_t Version = 1;

    // slot_00 to slot_05; the save manager's latest slot is what SaveSlot returns once set
    constexpr int32_t SaveSlots = 6;
    constexpr uintptr_t LatestSlot = 0x48;
    constexpr uint32_t Header = 12;
    constexpr const char* FileName = "korokcore.sav";
    constexpr const char* TemporaryName = "TemporaryKorokCore.sav";
    constexpr uint32_t ResetTypes = 32;   // GameData reset types, one bit each
    constexpr uint32_t Read = 0x72656164;   // 'read'

    // SaveDataMgr's file device, and what its thread hands it
    // 1.2.1 embeds its own device at OwnDevice, 1.4.3 points to it from there
    constexpr game::Ver Device = {0x70, 0x78}, Path = {0xb0, 0xb8}, Busy = {0x2d8, 0x2e0};
    constexpr uintptr_t OwnDevice = 0x8, Mounted = 0x58;
    constexpr uint32_t ShuttingDown = 0x40;
    constexpr uintptr_t LoadSlot = 0x58, SizeSlot = 0xb0, WriteSlot = 0x60;
    // 1.4.3's inlined write: the branch on its result jumps WrittenTaken on, the game's SaveArg at sp + WrittenArg
    constexpr uintptr_t WrittenTaken = 0x50, WrittenArg = 0x118;

    struct SaveArg {
        const char* path;
        const void* data;
        uint32_t size;
        uint32_t pad;
    };

    // filled the way the save thread fills its own
    struct LoadArg {
        const char* path;
        void* buffer;
        uint32_t bufferSize;
        uint8_t zero[0x18];
        uint16_t flags;
        uint32_t size;
        uint32_t pad;
        uint8_t last;
    };
    static_assert(offsetof(LoadArg, flags) == 0x2c && offsetof(LoadArg, size) == 0x30 && offsetof(LoadArg, last) == 0x38);

    struct FilePath {
        const char* path;
        int32_t size;
    };

    struct Section {
        const kc_plugin* plugin;
        kc_save_write_fn write;
        kc_save_read_fn read;
        void* user;
    };

    constinit List<Section> sections;

    // the file read passes from the save thread to the load, in the game's memory until the load takes it
    enum { Empty, Reading, Ready, Taking };
    constinit uint8_t* in;
    constinit uint32_t inSize;
    constinit std::atomic<int> inState{Empty};

    uint32_t Pad(uint32_t n) { return (n + 3) & ~3u; }
    void Put(uint8_t* at, uint32_t v) { memcpy(at, &v, 4); }
    uint32_t Get(const uint8_t* at) {
        uint32_t v;
        memcpy(&v, at, 4);
        return v;
    }

    // the game's own file 0 name (progress.sav), from the save file table
    const char* ProgressName() {
        void* mgr = *At<void**>(game::GameDataMgr);
        if (!mgr || Field<int32_t>(mgr, game::SaveFileCount) < 1) return nullptr;
        const char* format = Field<const char*>(Field<void*>(mgr, game::SaveFiles), 0);
        if (!format) return nullptr;
        const char* slash = strrchr(format, '/');
        return slash ? slash + 1 : format;
    }

    // our file beside the game's file 0, or false if path is another file
    bool OwnPath(const char* path, char* own, size_t size) {
        if (!path) return false;
        const char* name = nullptr;
        size_t dir = 0;
        if (!strcmp(path, game::TemporarySave)) {
            name = TemporaryName;
        } else {
            const char* progress = ProgressName();
            const char* slash = strrchr(path, '/');
            const char* file = slash ? slash + 1 : path;
            if (!progress || strcmp(file, progress)) return false;
            name = FileName;
            dir = file - path;
        }
        const size_t length = strlen(name);
        if (dir + length >= size) return false;
        memcpy(own, path, dir);
        memcpy(own + dir, name, length + 1);
        return true;
    }

    uint32_t Pack(uint8_t* out, uint32_t capacity) {
        uint32_t at = Header, count = 0;
        const uint32_t n = sections.Size();
        for (uint32_t i = 0; i < n; i++) {
            const Section& s = sections.Items()[i];
            const uint32_t length = strlen(s.plugin->name);
            const uint32_t head = 8 + Pad(length);
            if (at + head > capacity) break;
            const uint32_t room = capacity - at - head;
            uint32_t used = s.write(out + at + head, room & ~3u, s.user);
            if (used > (room & ~3u)) {
                kc_log("korokcore: %s wrote more than it had room for; its section is left out", s.plugin->name);
                used = 0;
            }
            Put(out + at, length);
            Put(out + at + 4, used);
            memset(out + at + 8, 0, Pad(length));
            memcpy(out + at + 8, s.plugin->name, length);
            memset(out + at + head + used, 0, Pad(used) - used);
            at += head + Pad(used);
            count++;
        }
        Put(out, Magic);
        Put(out + 4, Version);
        Put(out + 8, count);
        return at;
    }

    bool Find(const char* name, const uint8_t** data, uint32_t* size) {
        if (!in || inSize < Header || Get(in) != Magic || Get(in + 4) != Version) return false;
        const uint32_t length = strlen(name);
        uint32_t at = Header;
        for (uint32_t n = Get(in + 8); n > 0 && at + 8 <= inSize; n--) {
            const uint32_t nameLength = Get(in + at), used = Get(in + at + 4);
            const uint32_t head = 8 + Pad(nameLength);
            if (nameLength > inSize || used > inSize || at + head + used > inSize) return false;
            if (nameLength == length && !memcmp(in + at + 8, name, length)) {
                *data = in + at + head;
                *size = used;
                return true;
            }
            at += head + Pad(used);
        }
        return false;
    }

    void* DeviceOf(void* mgr) {
        if (void* device = Field<void*>(mgr, Device)) return device;
        return game::build == game::Build::V143 ? Field<void*>(mgr, OwnDevice) : static_cast<char*>(mgr) + OwnDevice;
    }

    // before the game reads its file 0: read ours from the same folder, once, the way the thread reads
    void ReadOwn(void* mgr) {
        char path[0x100];
        if (!OwnPath(Field<const char*>(mgr, Path), path, sizeof(path))) return;
        int state = inState.load(std::memory_order_acquire);
        if (state == Taking || !inState.compare_exchange_strong(state, Reading, std::memory_order_acquire)) return;
        GameFree(in);
        in = nullptr;
        void* device = DeviceOf(mgr);
        uint32_t size = 0;
        const FilePath file = {path, static_cast<int32_t>(strlen(path) + 1)};
        bool ok = Field<uint8_t>(device, Mounted) && !(Field<uint32_t>(mgr, Busy) & ShuttingDown) &&
                  Virtual<bool (*)(void*, uint32_t*, const FilePath*)>(device, SizeSlot)(device, &size, &file) &&
                  size >= Header && size <= KC_SAVE_MAX;
        if (ok && !(in = static_cast<uint8_t*>(GameAlloc(8, size)))) {
            kc_log("korokcore: no memory to read %s; its sections load empty", path);
            ok = false;
        }
        if (ok) {
            LoadArg arg = {};
            arg.path = path;
            arg.buffer = in;
            arg.bufferSize = size;
            arg.flags = 0x101;
            arg.size = size;
            ok = Virtual<void* (*)(void*, LoadArg*)>(device, LoadSlot)(device, &arg) != nullptr;
        }
        if (!ok) {
            GameFree(in);
            in = nullptr;
        }
        inSize = ok ? size : 0;
        inState.store(ok ? Ready : Empty, std::memory_order_release);
    }

    uint64_t (*CommandNext)(void*, void*, uint64_t, void*, void*, void*, void*, void*);
    uint64_t Command(void* mgr, void* a, uint64_t command, void* b, void* c, void* d, void* e, void* f) {
        if (command == Read) ReadOwn(mgr);
        return CommandNext(mgr, a, command, b, c, d, e, f);
    }

    // after the game writes its file 0, and before its write command ends, so the same commit takes ours
    void WriteOwn(void* device, const char* written, uint64_t (*write)(void*, const SaveArg*)) {
        char path[0x100];
        if (!OwnPath(written, path, sizeof(path))) return;
        // without memory for the sections, a file of none still replaces the last one beside this save
        alignas(8) uint8_t none[Header];
        uint8_t* out = sections.Size() ? static_cast<uint8_t*>(GameAlloc(8, KC_SAVE_MAX)) : nullptr;
        if (sections.Size() && !out) kc_log("korokcore: no memory to save the plugins' sections in %s", path);
        const SaveArg own = {path, out ? out : none, out ? Pack(out, KC_SAVE_MAX) : Pack(none, Header), 0};
        if (!(write(device, &own) & 1)) kc_log("korokcore: could not write %s", path);
        GameFree(out);
    }

    uint64_t (*WriteNext)(void*, const SaveArg*);
    uint64_t Write(void* device, const SaveArg* arg) {
        const uint64_t r = WriteNext(device, arg);
        if (r & 1) WriteOwn(device, arg->path, WriteNext);
        return r;
    }

    // 1.4.3: the branch on the write's result, with the device in x20
    uintptr_t Written(kc_regs* r, uintptr_t site, void*) {
        if (!(r->x[0] & 1)) return site + 4;
        void* device = reinterpret_cast<void*>(r->x[20]);
        WriteOwn(device, reinterpret_cast<const SaveArg*>(r->sp + WrittenArg)->path, Virtual<uint64_t (*)(void*, const SaveArg*)>(device, WriteSlot));
        return site + WrittenTaken;
    }
}

void StartSaves() {
    AddFunc(&core, game::SaveCommand, CoreOrder, reinterpret_cast<void*>(Command), reinterpret_cast<void**>(&CommandNext));
    if (game::SaveWritten) AddBranch(&core, game::SaveWritten, Written, nullptr);
    else AddFunc(&core, game::SaveFile, CoreOrder, reinterpret_cast<void*>(Write), reinterpret_cast<void**>(&WriteNext));
}

void RestoreSaved(bool fresh) {
    int ready = Ready;
    const bool have = inState.compare_exchange_strong(ready, Taking, std::memory_order_acquire);
    const uint32_t n = sections.Size();
    for (uint32_t i = 0; i < n; i++) {
        const Section& s = sections.Items()[i];
        const uint8_t* data = nullptr;
        uint32_t size = 0;
        if (!fresh && have) Find(s.plugin->name, &data, &size);
        s.read(data, size, s.user);
    }
    if (!have) return;
    GameFree(in);
    in = nullptr;
    inSize = 0;
    inState.store(Empty, std::memory_order_release);
}
}

int kc_save_section(kc_plugin* p, kc_save_write_fn write, kc_save_read_fn read, void* user) {
    if (!p || !write || !read) return KC_EARGS;
    if (kc::Closed()) return KC_ECLOSED;
    const uint32_t n = kc::sections.Size();
    for (uint32_t i = 0; i < n; i++)
        if (kc::sections.Items()[i].plugin == p) return KC_ECONFLICT;
    const int r = kc::HookLifecycle();
    return r != KC_OK ? r : kc::sections.Add({p, write, read, user});
}

bool kc_gamedata_reset(uint32_t n) {
    void* mgr = kc::Global(kc::game::GameDataMgr);
    if (!mgr || n >= kc::ResetTypes) return false;
    kc::Field<uint32_t>(mgr, kc::game::GameDataResetPending) |= 1u << n;
    return true;
}

int32_t kc_save_slot(void) {
    void* mgr = kc::Global(kc::game::SaveMgr);
    return mgr ? kc::At<int32_t (*)(void*)>(kc::game::SaveSlot)(mgr) : -1;
}

namespace {
    // save and autosave requests go to the autosave system, as the game's save node sends them
    void* AutoSaves() {
        void* scene = kc::Global(kc::game::SystemScene);
        if (kc::game::build == kc::game::Build::V143) return kc::Typed(kc::SceneSystem(scene, kc::game::AutoSaveSystem), kc::game::SaveSystemKey);
        return scene ? kc::At<void* (*)(void*, uint32_t)>(kc::game::SystemAt)(scene, kc::game::AutoSaveSystem) : nullptr;
    }
}

void kc_save_to(int32_t slot) {
    if (void* saves = AutoSaves()) kc::At<void (*)(void*, int32_t)>(kc::game::SaveTo)(saves, slot);
}

bool kc_load_slot(int32_t slot) {
    void* saves = kc::Global(kc::game::SaveMgr);
    if (!saves || slot < 0 || slot >= kc::SaveSlots || kc_event_playing()) return false;
    // the game's Retry flow loads the latest slot, and these flags keep it from the temporary save or skipping the load
    kc::Field<int32_t>(saves, kc::LatestSlot) = slot;
    kc_flag_set_bool(kc_flag_hash("System_IsSaveTemporaryStorage"), -1, false);
    kc_flag_set_bool(kc_flag_hash("IsSkipRetrySequence"), -1, false);
    if (!kc_event_start("DefaultParentEvent", nullptr)) return false;
    return kc_flag_set_string(kc_flag_hash("Sequence_EventResult"), -1, "Retry");
}

void kc_autosave(uint32_t kind) {
    if (void* saves = AutoSaves()) kc::At<void (*)(void*, uint32_t)>(kc::game::AutoSave)(saves, kind);
}
