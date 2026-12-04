// ChimpLab VR mod loader — Mono backend (confirmed from /files/il2cpp/etc/mono path)
// Quest arm64-v8a
// Mods:    /sdcard/Android/data/com.LILBIG4DEVSTUDIOS.ChimplabsRevived/files/mods/
// Plugins: /sdcard/Android/data/com.LILBIG4DEVSTUDIOS.ChimplabsRevived/files/plugins/

#include <jni.h>
#include <dlfcn.h>
#include <dirent.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/stat.h>
#include <android/log.h>

#define TAG  "ChimpLoader"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

#define PKG  "com.LILBIG4DEVSTUDIOS.ChimplabsRevived"
#define BASE "/sdcard/Android/data/" PKG "/files"
#define MODS    BASE "/mods"
#define PLUGINS BASE "/plugins"

// ── Mono API ─────────────────────────────────────────────────────────────────
typedef void* MonoDomain;
typedef void* MonoThread;
typedef void* MonoAssembly;
typedef void* MonoImageOpenStatus;

typedef MonoDomain*   (*mono_get_root_domain_t)();
typedef MonoThread*   (*mono_thread_attach_t)(MonoDomain*);
typedef MonoAssembly* (*mono_assembly_open_full_t)(const char*, MonoImageOpenStatus*, int);

static mono_get_root_domain_t   _mono_domain     = nullptr;
static mono_thread_attach_t     _mono_attach      = nullptr;
static mono_assembly_open_full_t _mono_open       = nullptr;

static const char* MONO_LIBS[] = {
    "libmono.so",
    "libmono-2.0.so",
    "libunity.so",
    nullptr
};

static bool resolve_mono()
{
    for (int i = 0; MONO_LIBS[i]; i++) {
        void* h = dlopen(MONO_LIBS[i], RTLD_NOLOAD | RTLD_NOW);
        if (!h) continue;

        _mono_domain = (mono_get_root_domain_t)   dlsym(h, "mono_get_root_domain");
        _mono_attach  = (mono_thread_attach_t)     dlsym(h, "mono_thread_attach");
        _mono_open    = (mono_assembly_open_full_t)dlsym(h, "mono_assembly_open_full");

        if (_mono_domain && _mono_attach && _mono_open) {
            LOGI("mono symbols resolved from %s", MONO_LIBS[i]);
            return true;
        }
        // reset and try next
        _mono_domain = nullptr;
        _mono_attach  = nullptr;
        _mono_open    = nullptr;
    }
    return false;
}

// ── Helpers ───────────────────────────────────────────────────────────────────
static void mkdirs(const char* path)
{
    struct stat st;
    if (stat(path, &st) == 0) return;
    if (mkdir(path, 0777) == 0)
        LOGI("created: %s", path);
    else
        LOGE("mkdir failed: %s", path);
}

static void load_dlls_from(const char* dir, MonoDomain* domain)
{
    DIR* d = opendir(dir);
    if (!d) { LOGI("dir empty/missing: %s", dir); return; }

    _mono_attach(domain);

    struct dirent* entry;
    while ((entry = readdir(d)) != nullptr) {
        const char* name = entry->d_name;
        size_t len = strlen(name);
        if (len < 5) continue;
        if (strcmp(name + len - 4, ".dll") != 0) continue;

        char path[512];
        snprintf(path, sizeof(path), "%s/%s", dir, name);
        LOGI("loading: %s", path);

        MonoAssembly* asm_ = _mono_open(path, nullptr, 0);
        if (asm_)
            LOGI("  OK: %s", name);
        else
            LOGE("  FAIL: %s", name);
    }
    closedir(d);
}

// ── Main thread ───────────────────────────────────────────────────────────────
static void* loader_thread(void*)
{
    LOGI("ChimpLoader waiting for Mono runtime...");

    // wait up to 30s for Unity to load mono
    bool found = false;
    for (int i = 0; i < 300; i++) {
        if (resolve_mono()) { found = true; break; }
        usleep(100000);
    }
    if (!found) {
        LOGE("timed out waiting for Mono — game may be pure IL2CPP?");
        return nullptr;
    }

    MonoDomain* domain = _mono_domain();
    if (!domain) {
        LOGE("mono_get_root_domain returned null");
        return nullptr;
    }

    // give Unity another 3s to finish initializing before we load mods
    sleep(3);

    mkdirs(BASE);
    mkdirs(MODS);
    mkdirs(PLUGINS);

    LOGI("loading plugins...");
    load_dlls_from(PLUGINS, domain);

    LOGI("loading mods...");
    load_dlls_from(MODS, domain);

    LOGI("ChimpLoader done");
    return nullptr;
}

// ── Entry point ───────────────────────────────────────────────────────────────
__attribute__((constructor))
static void on_load()
{
    pthread_t t;
    pthread_create(&t, nullptr, loader_thread, nullptr);
    pthread_detach(t);
}
