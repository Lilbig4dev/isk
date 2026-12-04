// ChimpLab VR mod loader — Mono backend, Quest arm64-v8a
// Folders created immediately on load, mods injected after runtime resolves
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

#define PKG     "com.LILBIG4DEVSTUDIOS.ChimplabsRevived"
#define BASE    "/sdcard/Android/data/" PKG "/files"
#define MODS    BASE "/mods"
#define PLUGINS BASE "/plugins"

typedef void* MonoDomain;
typedef void* MonoAssembly;

typedef MonoDomain*   (*mono_get_root_domain_t)();
typedef void*         (*mono_thread_attach_t)(MonoDomain*);
typedef MonoAssembly* (*mono_assembly_open_full_t)(const char*, void*, int);

static mono_get_root_domain_t    _domain  = nullptr;
static mono_thread_attach_t      _attach  = nullptr;
static mono_assembly_open_full_t _open    = nullptr;

// symbol name variants Unity uses on different versions
static const char* DOMAIN_SYMS[] = {
    "mono_get_root_domain", "mono_domain_get", nullptr
};
static const char* ATTACH_SYMS[] = {
    "mono_thread_attach", "mono_jit_thread_attach", nullptr
};
static const char* OPEN_SYMS[] = {
    "mono_assembly_open_full", "mono_assembly_open", nullptr
};
static const char* MONO_LIBS[] = {
    "libmono.so", "libmono-2.0.so", "libunity.so", nullptr
};

static void* find_sym(void* h, const char** names)
{
    for (int i = 0; names[i]; i++) {
        void* s = dlsym(h, names[i]);
        if (s) { LOGI("resolved %s", names[i]); return s; }
    }
    return nullptr;
}

static bool resolve_mono()
{
    for (int i = 0; MONO_LIBS[i]; i++) {
        void* h = dlopen(MONO_LIBS[i], RTLD_NOLOAD | RTLD_NOW);
        if (!h) continue;
        LOGI("found %s", MONO_LIBS[i]);
        _domain = (mono_get_root_domain_t)   find_sym(h, DOMAIN_SYMS);
        _attach = (mono_thread_attach_t)     find_sym(h, ATTACH_SYMS);
        _open   = (mono_assembly_open_full_t)find_sym(h, OPEN_SYMS);
        if (_domain && _attach && _open) return true;
        _domain = nullptr; _attach = nullptr; _open = nullptr;
    }
    return false;
}

static void mkdirs(const char* path)
{
    struct stat st;
    if (stat(path, &st) == 0) return;
    if (mkdir(path, 0777) == 0)
        LOGI("created dir: %s", path);
    else
        LOGE("mkdir failed: %s", path);
}

static void load_dlls_from(const char* dir)
{
    DIR* d = opendir(dir);
    if (!d) { LOGI("empty/missing: %s", dir); return; }

    MonoDomain* dom = _domain();
    if (!dom) { LOGE("domain is null"); closedir(d); return; }
    _attach(dom);

    struct dirent* entry;
    while ((entry = readdir(d)) != nullptr) {
        const char* name = entry->d_name;
        size_t len = strlen(name);
        if (len < 5 || strcmp(name + len - 4, ".dll") != 0) continue;
        char path[512];
        snprintf(path, sizeof(path), "%s/%s", dir, name);
        LOGI("loading %s", path);
        void* a = _open(path, nullptr, 0);
        LOGI(a ? "  OK: %s" : "  FAIL: %s", name);
    }
    closedir(d);
}

static void* loader_thread(void*)
{
    LOGI("loader thread started");

    // wait up to 30s for mono
    for (int i = 0; i < 300; i++) {
        if (resolve_mono()) break;
        usleep(100000);
        if (i == 299) {
            LOGI("mono not found — folders exist, but no dll injection");
            return nullptr;
        }
    }

    // extra 3s for Unity to finish init before we touch the runtime
    sleep(3);

    LOGI("loading plugins...");
    load_dlls_from(PLUGINS);
    LOGI("loading mods...");
    load_dlls_from(MODS);
    LOGI("done");
    return nullptr;
}

__attribute__((constructor))
static void on_load()
{
    // create folders immediately — before anything else
    mkdirs(BASE);
    mkdirs(MODS);
    mkdirs(PLUGINS);
    LOGI("folders ready");

    pthread_t t;
    pthread_create(&t, nullptr, loader_thread, nullptr);
    pthread_detach(t);
}
