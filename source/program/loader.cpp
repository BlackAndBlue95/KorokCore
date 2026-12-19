#include <algorithm>
#include <cstdio>
#include <cstring>

#include <nn/fs.hpp>
#include <nn/ro.hpp>

#include "core.hpp"
#include "lib/nx/kernel/svc.h"

namespace nn::crypto {
    void GenerateSha256Hash(void* out, size_t outSize, const void* data, size_t size);
}

namespace kc {
namespace {
    constexpr char Folder[] = "content:/korokcore/plugins";
    // nn::fs's "mount name already exists": another code mod mounted content: before the game did
    constexpr int ContentTaken = 0x7802;
    constexpr char Starting[] = "starting.txt";
    // a file name is a settings key, so it has at most 31 characters; nn::ro loads at most 64 modules into a process
    constexpr size_t MaxNros = 64, NameSize = 32, ImportSize = 64, HashSize = 32, HelpSize = 160, NeedsSize = 128;
    constexpr size_t Page = 0x1000, MaxImage = 64 << 20;
    // rtld's module object, which nn::ro writes where the NRO's MOD0 header points
    constexpr uint64_t ModuleObjectSize = 0xd0;
    constexpr size_t NrrHeaderSize = 0x350;
    constexpr uint32_t NrrProgramId = 0x330, NrrSize = 0x338, NrrHashes = 0x340, NrrCount = 0x344;
    constexpr int64_t DtNull = 0, DtHash = 4, DtRela = 7, DtRelaSize = 8, DtStrtab = 5, DtSymtab = 6, DtStrSize = 10, DtJmprel = 23, DtPltRelSize = 2;
    constexpr uint8_t BindWeak = 2;

    struct Nro {
        char file[NameSize];
        uint8_t* image;
        uint64_t size;
        uint64_t bss;             // the buffer nn::ro maps after the image
        uint8_t hash[HashSize];
        const char* refused;
        char missing[ImportSize];
        char needs[NeedsSize];
        bool loaded;
        bool started;
        bool stopped;
        nn::ro::Module module;
    };

    // one for each NRO in the folder, kept for the run: nn::ro writes to each one's module
    constinit Nro* nros;
    constinit size_t nroCount;
    constinit nn::ro::RegistrationInfo registration;
    constinit bool tried;
    void* (*alignedAlloc)(size_t, size_t);
    void (*gameFree)(void*);
    int (*MountContentNext)(void*, void*);

    kc_plugin* Self() { return const_cast<kc_plugin*>(&core); }

    constexpr uint32_t Magic(const char (&s)[5]) { return s[0] | s[1] << 8 | s[2] << 16 | uint32_t(s[3]) << 24; }
    constexpr uint64_t AlignUp(uint64_t v, uint64_t a) { return (v + a - 1) & ~(a - 1); }

    template <typename T> bool Read(const Nro& n, uint64_t at, T* out) {
        if (at > n.size || n.size - at < sizeof(T)) return false;
        memcpy(out, n.image + at, sizeof(T));
        return true;
    }

    // the NUL-terminated string at, or null
    const char* String(const Nro& n, uint64_t at, uint64_t end) {
        if (at >= end || end > n.size) return nullptr;
        const void* nul = memchr(n.image + at, 0, end - at);
        return nul ? reinterpret_cast<const char*>(n.image + at) : nullptr;
    }

    // every symbol a relocation table imports has to be there to bind, or the load would fail inside nn::ro
    const char* CheckImports(Nro& n, uint64_t table, uint64_t size, uint64_t symtab, uint64_t strtab, uint64_t strsz) {
        for (uint64_t at = table; at < table + size; at += 24) {
            uint64_t info, sym;
            uint32_t name;
            uint8_t bind;
            uint16_t section;
            if (!Read(n, at + 8, &info)) return "a broken relocation table";
            if (!(sym = info >> 32)) continue;
            const uint64_t entry = symtab + sym * 24;
            if (!Read(n, entry, &name) || !Read(n, entry + 4, &bind) || !Read(n, entry + 6, &section)) return "a broken symbol table";
            if (section || bind >> 4 == BindWeak) continue;
            const char* s = String(n, strtab + name, strtab + strsz);
            if (!s) return "a broken string table";
            uintptr_t address;
            if (nn::ro::LookupSymbol(&address, s) != 0) {
                snprintf(n.missing, sizeof(n.missing), "%s", s);
                return "an import nothing loaded defines";
            }
        }
        return nullptr;
    }

    // kc_plugin_needs, read from the file before any of the plugin runs; the symbol count comes from the hash table
    const char* ReadNeeds(Nro& n, uint64_t symtab, uint64_t strtab, uint64_t strsz, uint64_t hash) {
        uint32_t count = 0;
        if (hash) {
            if (!Read(n, hash + 4, &count)) return "a broken hash table";
        } else if (strtab > symtab) {
            count = uint32_t((strtab - symtab) / 24);
        }
        for (uint32_t i = 1; i < count; i++) {
            const uint64_t entry = symtab + uint64_t(i) * 24;
            uint32_t name;
            uint16_t section;
            uint64_t value, size;
            if (!Read(n, entry, &name) || !Read(n, entry + 6, &section) || !Read(n, entry + 8, &value) || !Read(n, entry + 16, &size))
                return "a broken symbol table";
            const char* s = String(n, strtab + name, strtab + strsz);
            if (!s) return "a broken string table";
            if (!section || strcmp(s, "kc_plugin_needs")) continue;
            const char* list = size && size <= NeedsSize ? String(n, value, value + size) : nullptr;
            if (!list) return "a kc_plugin_needs that is not a short string";
            memcpy(n.needs, list, strlen(list) + 1);
            return nullptr;
        }
        return nullptr;
    }

    // the reason the NRO cannot load, or null
    const char* Check(Nro& n) {
        uint32_t magic, size, mod, bss;
        if (!Read(n, 0x10, &magic) || magic != Magic("NRO0") || !Read(n, 0x18, &size) || size != n.size || !Read(n, 0x38, &bss)) return "not an NRO";
        int32_t dynamic, bssStart, bssEnd, object;
        if (!Read(n, 4, &mod) || !Read(n, mod, &magic) || magic != Magic("MOD0") || !Read(n, mod + 4, &dynamic) || !Read(n, mod + 8, &bssStart) ||
            !Read(n, mod + 0xc, &bssEnd) || !Read(n, mod + 0x18, &object))
            return "no MOD0 header";
        const int64_t from = int64_t(mod) + bssStart, to = int64_t(mod) + bssEnd, at = int64_t(mod) + object;
        if (from > at || at + int64_t(ModuleObjectSize) > to || to > int64_t(n.size + bss)) return "no room in its bss for the module object";

        uint64_t symtab = 0, strtab = 0, strsz = 0, hash = 0, rela = 0, relasz = 0, jmprel = 0, pltsz = 0;
        for (uint64_t d = uint64_t(int64_t(mod) + dynamic);; d += 16) {
            int64_t tag;
            uint64_t value;
            if (!Read(n, d, &tag) || !Read(n, d + 8, &value)) return "a broken dynamic section";
            if (tag == DtNull) break;
            if (tag == DtSymtab) symtab = value;
            else if (tag == DtStrtab) strtab = value;
            else if (tag == DtStrSize) strsz = value;
            else if (tag == DtHash) hash = value;
            else if (tag == DtRela) rela = value;
            else if (tag == DtRelaSize) relasz = value;
            else if (tag == DtJmprel) jmprel = value;
            else if (tag == DtPltRelSize) pltsz = value;
        }
        if (!symtab || !strtab) return "no symbol table";
        if (const char* r = CheckImports(n, rela, relasz, symtab, strtab, strsz)) return r;
        if (const char* r = CheckImports(n, jmprel, pltsz, symtab, strtab, strsz)) return r;
        return ReadNeeds(n, symtab, strtab, strsz, hash);
    }

    constexpr char TurnedOff[] = "turned off";
    constexpr char NeedsMissing[] = "needs a plugin that is not installed", NeedsStopped[] = "needs a plugin that is not running";

    // the plugin's row on the settings page stores 1 or 0 under its file name
    bool Off(const char* file) {
        char value[8];
        return kc_config_string(Self(), file, value, sizeof(value)) && !strcmp(value, "0");
    }

    // its page is named after the file until the plugin names it
    void AddPage(const Nro& n) {
        char title[NameSize];
        snprintf(title, sizeof(title), "%.*s", int(strlen(n.file) - 4), n.file);
        if (!AddPluginPage(n.file, title)) kc_log("korokcore: %s has no page in the settings", n.file);
    }

    // the caption of its page's row and load toggle says how the plugin's start went
    void Report(const Nro& n) {
        char text[HelpSize];
        if (!n.refused)
            snprintf(text, sizeof(text), "%s is running. Turning it off takes effect the next time the game starts.", n.file);
        else if (n.stopped)
            snprintf(text, sizeof(text), "%s stopped the game while it started, so it was turned off. Turn it on to try it again.", n.file);
        else if (n.refused == TurnedOff)
            snprintf(text, sizeof(text), "%s is turned off. Turning it on takes effect the next time the game starts.", n.file);
        else if (n.refused == NeedsMissing || n.refused == NeedsStopped)
            snprintf(text, sizeof(text), "%s needs %s, which is %s.", n.file, n.missing, n.refused == NeedsMissing ? "not installed" : "not running");
        else if (n.missing[0])
            snprintf(text, sizeof(text), "%s did not load: %s (%s).", n.file, n.refused, n.missing);
        else
            snprintf(text, sizeof(text), "%s %s: %s.", n.file, n.loaded ? "did not start" : "did not load", n.refused);
        const bool off = n.refused == TurnedOff || n.refused == NeedsMissing || n.refused == NeedsStopped || n.stopped;
        const PluginState state = !n.refused ? PluginState::Running : off ? PluginState::Off : PluginState::Failed;
        PluginReport(n.file, state, text);
    }

    // reads the plugin into a page-aligned buffer of the game's heap, which nn::ro maps as the module's memory
    const char* Open(Nro& n) {
        char path[0x300];
        snprintf(path, sizeof(path), "%s/%s", Folder, n.file);
        nn::fs::FileHandle h;
        if (nn::fs::OpenFile(&h, path, nn::fs::OpenMode_Read) != 0) return "cannot be opened";
        long length = 0;
        const char* r = nullptr;
        if (nn::fs::GetFileSize(&length, h) != 0 || length <= 0 || uint64_t(length) > MaxImage || uint64_t(length) % Page) r = "not an NRO";
        else if (!(n.image = static_cast<uint8_t*>(alignedAlloc(Page, uint64_t(length))))) r = "too big for the game's heap";
        else if (nn::fs::ReadFile(h, 0, n.image, uint64_t(length)) != 0) r = "cannot be read";
        nn::fs::CloseFile(h);
        n.size = uint64_t(length);
        return r;
    }

    void Find() {
        nn::fs::DirectoryHandle dir;
        if (nn::fs::OpenDirectory(&dir, Folder, nn::fs::OpenDirectoryMode_File) != 0) return;
        long files = 0;
        if (nn::fs::GetDirectoryEntryCount(&files, dir) == 0 && files > 0) {
            const size_t room = std::min(size_t(files), MaxNros);
            if ((nros = static_cast<Nro*>(Keep(room * sizeof(Nro), alignof(Nro))))) memset(nros, 0, room * sizeof(Nro));
            else kc_log("korokcore: no plugins will load: no memory to list them");
            nn::fs::DirectoryEntry entry;
            long count;
            while (nros && nn::fs::ReadDirectory(&count, &entry, dir, 1) == 0 && count == 1) {
                const size_t length = strlen(entry.m_Name);
                if (length < 5 || strcmp(entry.m_Name + length - 4, ".nro")) continue;
                if (length >= NameSize || nroCount == room) {
                    kc_log("korokcore: %s not loaded: %s", entry.m_Name, length >= NameSize ? "its name is too long" : "too many plugins");
                    continue;
                }
                memcpy(nros[nroCount++].file, entry.m_Name, length + 1);
            }
        }
        nn::fs::CloseDirectory(dir);
        std::sort(nros, nros + nroCount, [](const Nro& a, const Nro& b) { return strcmp(a.file, b.file) < 0; });
    }

    // null once nn::ro has the hashes of every plugin that passed its checks
    const char* Register() {
        struct Hash {
            uint8_t b[HashSize];
        };
        size_t count = 0;
        for (size_t i = 0; i < nroCount; i++) count += !nros[i].refused;
        if (!count) return nullptr;
        const size_t size = AlignUp(NrrHeaderSize + count * HashSize, Page);
        auto* nrr = static_cast<uint8_t*>(alignedAlloc(Page, size));
        if (!nrr) return "no memory for the plugin list";
        memset(nrr, 0, size);
        Hash* hashes = reinterpret_cast<Hash*>(nrr + NrrHeaderSize);
        for (size_t i = 0, k = 0; i < nroCount; i++)
            if (!nros[i].refused) memcpy(hashes[k++].b, nros[i].hash, HashSize);
        // nn::ro wants the hashes sorted
        std::sort(hashes, hashes + count, [](const Hash& a, const Hash& b) { return memcmp(a.b, b.b, HashSize) < 0; });
        uint64_t program = 0;
        svcGetInfo(&program, InfoType_ProgramId, CUR_PROCESS_HANDLE, 0);
        const uint32_t magic = Magic("NRR0"), total = uint32_t(size), offset = NrrHeaderSize, n = uint32_t(count);
        memcpy(nrr, &magic, 4);
        memcpy(nrr + NrrProgramId, &program, 8);
        memcpy(nrr + NrrSize, &total, 4);
        memcpy(nrr + NrrHashes, &offset, 4);
        memcpy(nrr + NrrCount, &n, 4);
        const Result r = nn::ro::RegisterModuleInfo(&registration, nrr);
        if (r == 0) return nullptr;
        kc_log("korokcore: nn::ro refused the plugin list (%#x)", r);
        return "nn::ro refused the plugin list";
    }

    // its main runs inside the safe-mode window: a crash there turns the plugin off at the next boot
    void Start(Nro& n) {
        kc_file_write(Self(), Starting, n.file, uint32_t(strlen(n.file)));
        size_t bss = 0;
        Result r = nn::ro::GetBufferSize(&bss, n.image);
        void* buffer = r == 0 ? alignedAlloc(Page, AlignUp(bss, Page)) : nullptr;
        if (r != 0 || !buffer) {
            n.refused = "no memory for its bss";
            return;
        }
        n.bss = AlignUp(bss, Page);
        if ((r = nn::ro::LoadModule(&n.module, n.image, buffer, n.bss, nn::ro::BindFlag_Now)) != 0) {
            n.refused = "nn::ro could not load it";
            kc_log("korokcore: %s: nn::ro::LoadModule failed (%#x)", n.file, r);
            return;
        }
        // nn::ro now maps the image as the module, so the buffer is not read again
        n.image = nullptr;
        n.loaded = true;
        uintptr_t main = 0;
        if (nn::ro::LookupModuleSymbol(&main, &n.module, "kc_plugin_main") != 0 || !main) {
            n.refused = "it exports no kc_plugin_main";
            return;
        }
        PluginsFrom(n.file);
        reinterpret_cast<void (*)()>(main)();
        PluginsFrom(nullptr);
        n.started = true;
    }

    const Nro* Named(const char* name, size_t length) {
        for (size_t i = 0; i < nroCount; i++)
            if (strlen(nros[i].file) == length + 4 && !strncmp(nros[i].file, name, length)) return &nros[i];
        return nullptr;
    }

    enum class Need { Wait, Go, Never };

    // Wait names the plugin waited on in n.missing; Never also turns n off
    Need Needs(Nro& n) {
        for (const char* at = n.needs; *at;) {
            const size_t length = strcspn(at, " ");
            if (length) {
                const Nro* need = Named(at, length);
                if (!need || need->refused || !need->started) snprintf(n.missing, sizeof(n.missing), "%.*s.nro", int(length), at);
                if (!need || need->refused) {
                    n.refused = need ? NeedsStopped : NeedsMissing;
                    return Need::Never;
                }
                if (!need->started) return Need::Wait;
            }
            at += length + (at[length] == ' ');
        }
        n.missing[0] = 0;
        return Need::Go;
    }

    // each plugin starts after the plugins it needs; plugins that wait on each other never start
    void StartAll() {
        for (bool progress = true; progress;) {
            progress = false;
            for (size_t i = 0; i < nroCount; i++) {
                Nro& n = nros[i];
                if (n.refused || n.started) continue;
                const Need need = Needs(n);
                if (need == Need::Wait) continue;
                if (need == Need::Go) Start(n);
                progress = true;
            }
        }
        for (size_t i = 0; i < nroCount; i++)
            if (!nros[i].refused && !nros[i].started) nros[i].refused = NeedsStopped;
    }

    void LoadPlugins() {
        nn::ro::Initialize();
        uintptr_t alloc = 0;
        const char* failed = nn::ro::LookupSymbol(&alloc, "aligned_alloc") != 0 || !alloc ? "the game exports no aligned_alloc" : nullptr;
        alignedAlloc = reinterpret_cast<void* (*)(size_t, size_t)>(alloc);
        uintptr_t release = 0;
        if (nn::ro::LookupSymbol(&release, "free") == 0) gameFree = reinterpret_cast<void (*)(void*)>(release);
        Find();
        if (!nroCount) return;
        char last[NameSize] = {};
        if (kc_file_read(Self(), Starting, last, sizeof(last) - 1) > 0) {
            kc_config_set(Self(), last, "0");
            kc_file_write(Self(), Starting, "", 0);
            kc_log("korokcore: %s stopped the game while it started last time; it stays off until it is turned on in the settings", last);
        }
        for (size_t i = 0; i < nroCount; i++) {
            AddPage(nros[i]);
            nros[i].stopped = !strcmp(nros[i].file, last);
        }
        for (size_t i = 0; i < nroCount; i++) {
            Nro& n = nros[i];
            if (Off(n.file)) n.refused = TurnedOff;
            else if (failed) n.refused = failed;
            else if (!(n.refused = Open(n)) && !(n.refused = Check(n))) {
                nn::crypto::GenerateSha256Hash(n.hash, HashSize, n.image, n.size);
                for (size_t j = 0; j < i; j++)
                    if (!nros[j].refused && !memcmp(nros[j].hash, n.hash, HashSize)) n.refused = "a copy of another plugin";
            }
        }
        if (!failed) failed = Register();
        if (failed) {
            for (size_t i = 0; i < nroCount; i++)
                if (!nros[i].refused) nros[i].refused = failed;
        } else {
            StartAll();
        }
        kc_file_write(Self(), Starting, "", 0);
        for (size_t i = 0; i < nroCount; i++) {
            const Nro& n = nros[i];
            if (!n.refused) kc_log("korokcore: %s loaded (%llu KB)", n.file, (unsigned long long)((n.size + n.bss) >> 10));
            else if (n.missing[0]) kc_log("korokcore: %s not loaded: %s (%s)", n.file, n.refused, n.missing);
            else kc_log("korokcore: %s %s: %s", n.file, n.loaded ? "loaded, not started" : "not loaded", n.refused);
            Report(n);
        }
    }

    // after the game mounts its files; plugins load before the module list closes registration
    int MountContent(void* self, void* heap) {
        const int r = MountContentNext(self, heap);
        if ((r == 0 || r == ContentTaken) && !tried) {
            tried = true;
            LoadPlugins();
        }
        return r;
    }
}

// the size rounded up to a multiple of align, which C11's aligned_alloc asks for
void* GameAlloc(size_t align, size_t size) {
    if (!alignedAlloc || !gameFree || size > SIZE_MAX - align) return nullptr;
    return alignedAlloc(align, (size + align - 1) & ~(align - 1));
}

void GameFree(void* p) {
    if (p && gameFree) gameFree(p);
}

void StartPlugins() {
    if (AddFunc(&core, game::MountContent, CoreOrder, reinterpret_cast<void*>(MountContent), reinterpret_cast<void**>(&MountContentNext)) != KC_OK)
        kc_log("korokcore: no plugins will load: the mount hook was refused");
}
}

void* kc_alloc(size_t size, size_t align) {
    if (align & (align - 1) || align > 0x1000) return nullptr;
    return kc::GameAlloc(std::max(align, size_t(16)), size ? size : 1);
}

void kc_free(void* p) { kc::GameFree(p); }
