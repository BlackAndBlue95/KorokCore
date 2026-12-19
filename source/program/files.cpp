#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <nn/fs.hpp>

#include "core.hpp"

// SDK functions the game does not import; the module links them by name
namespace nn::fs {
    Result MountSdCard(char const* mount);
    Result DeleteFile(char const* path);
}

// the game's entry, exported by its main module
extern "C" void nnMain();

namespace kc {
namespace {
    // the SD card under a name of our own: other code mods mount it as "sd", and a name can only be mounted once
    constexpr char MountName[] = "korokcore";
    constexpr char Root[] = "korokcore:/korokcore";
    constexpr size_t PathSize = 0x300;   // the SDK's path limit
    constexpr char ConfigName[] = "config.txt";
    constexpr char LogName[] = "korokcore.log";
    constexpr size_t LogLine = 0x200;
    constexpr size_t EarlySize = 0x1000;

    constinit std::atomic_flag mountBusy, logBusy, configBusy;
    constinit bool mountTried, mounted, fsReady;
    constinit std::atomic<uint32_t> configWrites;

    // lines logged while the SDK cannot open files yet, written out once it can
    constinit char early[EarlySize];
    constinit size_t earlyUsed;

    bool Mount() {
        if (!fsReady) return false;
        while (mountBusy.test_and_set(std::memory_order_acquire)) {}
        if (!mountTried) {
            mountTried = true;
            mounted = nn::fs::MountSdCard(MountName) == 0;
            if (mounted) nn::fs::CreateDirectory(Root);
        }
        const bool ok = mounted;
        mountBusy.clear(std::memory_order_release);
        return ok;
    }

    bool ValidName(const char* name) { return name && *name && !strchr(name, '/') && !strchr(name, ':') && !strchr(name, '\\'); }

    bool PluginDir(const kc_plugin* p, char (&out)[PathSize]) { return snprintf(out, sizeof(out), "%s/%s", Root, p->name) < int(sizeof(out)); }

    bool FilePath(const kc_plugin* p, const char* name, char (&out)[PathSize]) {
        return ValidName(name) && snprintf(out, sizeof(out), "%s/%s/%s", Root, p->name, name) < int(sizeof(out));
    }

    // the file's size, copying up to size bytes of it; -1 if it cannot be read
    int32_t ReadBytes(const char* path, void* buf, uint32_t size) {
        nn::fs::FileHandle h;
        if (nn::fs::OpenFile(&h, path, nn::fs::OpenMode_Read) != 0) return -1;
        int32_t result = -1;
        long length = 0;
        if (nn::fs::GetFileSize(&length, h) == 0 && length <= INT32_MAX) {
            const long n = length < long(size) ? length : long(size);
            if (n == 0 || nn::fs::ReadFile(h, 0, buf, n) == 0) result = int32_t(length);
        }
        nn::fs::CloseFile(h);
        return result;
    }

    // a whole file and a NUL after it, in the game's heap; missing when it cannot be opened
    char* ReadText(const char* path, bool& missing) {
        missing = false;
        nn::fs::FileHandle h;
        if (nn::fs::OpenFile(&h, path, nn::fs::OpenMode_Read) != 0) {
            missing = true;
            return nullptr;
        }
        long length = 0;
        char* text = nullptr;
        if (nn::fs::GetFileSize(&length, h) == 0 && length >= 0 && length < INT32_MAX)
            text = static_cast<char*>(GameAlloc(8, size_t(length) + 1));
        if (text && length && nn::fs::ReadFile(h, 0, text, length) != 0) {
            GameFree(text);
            text = nullptr;
        }
        if (text) text[length] = 0;
        nn::fs::CloseFile(h);
        return text;
    }

    bool WriteBytes(const char* path, const void* buf, uint32_t size) {
        nn::fs::DeleteFile(path);
        if (nn::fs::CreateFile(path, size) != 0) return false;
        nn::fs::FileHandle h;
        if (nn::fs::OpenFile(&h, path, nn::fs::OpenMode_Write) != 0) return false;
        bool ok = size == 0 || nn::fs::WriteFile(h, 0, buf, size, nn::fs::WriteOption::CreateOption(nn::fs::WriteOptionFlag_Flush)) == 0;
        if (ok) ok = nn::fs::FlushFile(h) == 0;
        nn::fs::CloseFile(h);
        return ok;
    }

    // whole lines, each already ending in a newline
    void AppendToLog(const char* lines, size_t size) {
        if (!Mount()) return;
        char path[PathSize];
        snprintf(path, sizeof(path), "%s/%s", Root, LogName);
        // writing past the end of a file needs the append mode, or the SDK aborts the game
        constexpr int Mode = nn::fs::OpenMode_Write | nn::fs::OpenMode_Append;
        nn::fs::FileHandle h;
        if (nn::fs::OpenFile(&h, path, Mode) != 0) {
            if (nn::fs::CreateFile(path, 0) != 0 || nn::fs::OpenFile(&h, path, Mode) != 0) return;
        }
        long length = 0;
        if (nn::fs::GetFileSize(&length, h) == 0)
            nn::fs::WriteFile(h, length, lines, size, nn::fs::WriteOption::CreateOption(nn::fs::WriteOptionFlag_Flush));
        nn::fs::CloseFile(h);
    }

    // the SDK calls nnMain once its own startup, the file system's included, is done
    HOOK_DEFINE_TRAMPOLINE(GameMain) {
        static void Callback() {
            while (logBusy.test_and_set(std::memory_order_acquire)) {}
            fsReady = true;
            if (earlyUsed) AppendToLog(early, earlyUsed);
            earlyUsed = 0;
            logBusy.clear(std::memory_order_release);
            Orig();
        }
    };

    struct Span {
        const char* b;
        const char* e;
    };

    Span Trim(const char* b, const char* e) {
        while (b < e && (*b == ' ' || *b == '\t' || *b == '\r')) b++;
        while (e > b && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) e--;
        return {b, e};
    }

    bool Same(Span s, const char* key) {
        const size_t n = strlen(key);
        return size_t(s.e - s.b) == n && memcmp(s.b, key, n) == 0;
    }

    // the key and value of one line; false for blank lines, comments and lines without =
    bool Split(const char* b, const char* e, Span* key, Span* value) {
        const Span line = Trim(b, e);
        if (line.b == line.e || *line.b == '#') return false;
        const char* eq = static_cast<const char*>(memchr(line.b, '=', size_t(line.e - line.b)));
        if (!eq) return false;
        *key = Trim(line.b, eq);
        *value = Trim(eq + 1, line.e);
        return key->b < key->e;
    }

    bool Lookup(const char* text, const char* key, Span* value) {
        for (const char* b = text; *b;) {
            const char* e = strchr(b, '\n');
            if (!e) e = b + strlen(b);
            Span k, v;
            if (Split(b, e, &k, &v) && Same(k, key)) {
                *value = v;
                return true;
            }
            b = *e ? e + 1 : e;
        }
        return false;
    }

    // the config with keys set to values, every line of the key replaced and a new key added at the end: its size,
    // and the text itself when there is somewhere to put it
    size_t Rewrite(const char* text, const char* const* keys, const char* const* values, size_t count, char* out) {
        size_t n = 0;
        auto put = [&](const char* s, size_t len) {
            if (out) memcpy(out + n, s, len);
            n += len;
        };
        auto line = [&](size_t i) {
            put(keys[i], strlen(keys[i]));
            put(" = ", 3);
            put(values[i], strlen(values[i]));
            put("\n", 1);
        };
        bool done[MaxConfigKeys] = {};
        for (const char* b = text; *b;) {
            const char* e = strchr(b, '\n');
            if (!e) e = b + strlen(b);
            Span k, v;
            size_t i = count;
            if (Split(b, e, &k, &v))
                for (i = 0; i < count && !Same(k, keys[i]); i++) {}
            if (i < count) {
                line(i);
                done[i] = true;
            } else {
                put(b, size_t(e - b));
                put("\n", 1);
            }
            b = *e ? e + 1 : e;
        }
        for (size_t i = 0; i < count; i++)
            if (!done[i]) line(i);
        return n;
    }

    bool Number(const Span& v, char (&tmp)[0x40]) {
        const size_t n = size_t(v.e - v.b) < sizeof(tmp) - 1 ? size_t(v.e - v.b) : sizeof(tmp) - 1;
        memcpy(tmp, v.b, n);
        tmp[n] = 0;
        return n > 0;
    }
}

void StartFiles() { GameMain::InstallAtFuncPtr(nnMain); }

bool FilesReady() { return Mount(); }

uint32_t ConfigWrites() { return configWrites.load(std::memory_order_relaxed); }

char* ReadConfig(const kc_plugin* p, bool* failed) {
    char path[PathSize];
    bool missing = true;
    char* text = p && Mount() && FilePath(p, ConfigName, path) ? ReadText(path, missing) : nullptr;
    if (failed) *failed = !text && !missing;
    return text;
}

namespace {
    // key's value as text, cut to fit out; false if the plugin's config has no such key
    bool ConfigValue(const kc_plugin* p, const char* key, char* out, size_t size) {
        char* text = ReadConfig(p);
        Span v;
        const bool found = text && Lookup(text, key, &v);
        if (found) {
            const size_t n = size_t(v.e - v.b) < size - 1 ? size_t(v.e - v.b) : size - 1;
            memcpy(out, v.b, n);
            out[n] = 0;
        }
        GameFree(text);
        return found;
    }
}

bool ConfigFloat(const char* text, const char* key, float* out) {
    Span v;
    char tmp[0x40];
    if (!Lookup(text, key, &v) || !Number(v, tmp)) return false;
    char* end;
    const float x = strtof(tmp, &end);
    if (*end) return false;
    *out = x;
    return true;
}

void AppendLog(const char* text, size_t size) {
    char line[LogLine + 1];
    const size_t n = size < LogLine ? size : LogLine;
    memcpy(line, text, n);
    line[n] = '\n';
    while (logBusy.test_and_set(std::memory_order_acquire)) {}
    if (fsReady) {
        AppendToLog(line, n + 1);
    } else if (EarlySize - earlyUsed >= n + 1) {
        memcpy(early + earlyUsed, line, n + 1);
        earlyUsed += n + 1;
    }
    logBusy.clear(std::memory_order_release);
}

bool SetConfig(kc_plugin* p, const char* const* keys, const char* const* values, size_t count) {
    if (!p || !count || count > MaxConfigKeys) return false;
    for (size_t i = 0; i < count; i++)
        if (!keys[i] || !*keys[i] || !values[i]) return false;
    while (configBusy.test_and_set(std::memory_order_acquire)) {}
    // a file that is there but can't be read whole stays as it is, rather than lose the lines that weren't read
    bool failed = false;
    char* text = ReadConfig(p, &failed);
    bool ok = false;
    if (!failed) {
        const char* from = text ? text : "";
        const size_t n = Rewrite(from, keys, values, count, nullptr);
        if (char* out = n < INT32_MAX ? static_cast<char*>(GameAlloc(8, n)) : nullptr) {
            Rewrite(from, keys, values, count, out);
            ok = kc_file_write(p, ConfigName, out, uint32_t(n));
            GameFree(out);
        }
    }
    GameFree(text);
    configBusy.clear(std::memory_order_release);
    return ok;
}
}

using kc::Span;

int32_t kc_file_read(kc_plugin* p, const char* name, void* buf, uint32_t size) {
    char path[kc::PathSize];
    if (!p || (!buf && size) || !kc::Mount() || !kc::FilePath(p, name, path)) return -1;
    return kc::ReadBytes(path, buf, size);
}

bool kc_file_write(kc_plugin* p, const char* name, const void* buf, uint32_t size) {
    char dir[kc::PathSize], path[kc::PathSize];
    if (!p || (!buf && size) || !kc::Mount() || !kc::PluginDir(p, dir) || !kc::FilePath(p, name, path)) return false;
    nn::fs::CreateDirectory(dir);
    if (!strcmp(name, kc::ConfigName)) kc::configWrites.fetch_add(1, std::memory_order_relaxed);
    return kc::WriteBytes(path, buf, size);
}

bool kc_file_exists(kc_plugin* p, const char* name) {
    char path[kc::PathSize];
    if (!p || !kc::Mount() || !kc::FilePath(p, name, path)) return false;
    nn::fs::FileHandle h;
    if (nn::fs::OpenFile(&h, path, nn::fs::OpenMode_Read) != 0) return false;
    nn::fs::CloseFile(h);
    return true;
}

bool kc_config_string(kc_plugin* p, const char* key, char* out, uint32_t size) {
    return key && out && size && kc::ConfigValue(p, key, out, size);
}

bool kc_config_int(kc_plugin* p, const char* key, int32_t* out) {
    char tmp[0x40];
    if (!out || !key || !kc::ConfigValue(p, key, tmp, sizeof(tmp)) || !tmp[0]) return false;
    char* end;
    const long x = strtol(tmp, &end, 0);
    if (*end) return false;
    *out = int32_t(x);
    return true;
}

bool kc_config_float(kc_plugin* p, const char* key, float* out) {
    char tmp[0x40];
    if (!out || !key || !kc::ConfigValue(p, key, tmp, sizeof(tmp)) || !tmp[0]) return false;
    char* end;
    const float x = strtof(tmp, &end);
    if (*end) return false;
    *out = x;
    return true;
}

bool kc_config_set(kc_plugin* p, const char* key, const char* value) { return kc::SetConfig(p, &key, &value, 1); }
