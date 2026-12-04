// ChimpLab VR mod loader .so
// Quest IL2CPP, arm64-v8a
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

#define TAG     "ChimpLoader"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

#define PKG     "com.LILBIG4DEVSTUDIOS.ChimplabsRevived"
#define BASE    "/sdcard/Android/data/" PKG "/files"
#define MODS    BASE "/mods"
#define PLUGINS BASE "/plugins"

// ── IL2CPP domain/thread attach ──────────────────────────────────────────────
typedef void* (*il2cpp_domain_get_t)();
typedef void* (*il2cpp_thread_attach_t)(void*);
typedef void* (*il2cpp_assembly_load_t)(void*, const char*);
typedef void* (*il2cpp_resolve_icall_t)(const char*);

static il2cpp_domain_get_t    _domain_get    = nullptr;
static il2cpp_thread_attach_t _thread_attach = nullptr;
static il2cpp_assembly_load_t _asm_load      = nullptr;

static bool resolve_il2cpp()
{
    void* ga = dlopen("libil2cpp.so", RTLD_NOLOAD | RTLD_NOW);
    if (!ga) ga = dlopen("libGameAssembly.so", RTLD_NOLOAD | RTLD_NOW);
    if (!ga) {
        LOGE("libil2cpp not found in process maps");
        return false;
    }
    _domain_get    = (il2cpp_domain_get_t)   dlsym(ga, "il2cpp_domain_get");
    _thread_attach = (il2cpp_thread_attach_t)dlsym(ga, "il2cpp_thread_attach");
    _asm_load      = (il2cpp_assembly_load_t)dlsym(ga, "il2cpp_domain_assembly_open");
    if (!_domain_get || !_thread_attach || !_asm_load) {
        LOGE("failed to resolve il2cpp symbols");
        return false;
    }
    LOGI("il2cpp symbols resolved");
    return true;
}

// ── Make directories ──────────────────────────────────────────────────────────
static void mkdirs(const char* path)
{
    struct stat st;
    if (stat(path, &st) == 0) return;
    mkdir(path, 0777);
    if (stat(path, &st) != 0)
        LOGE("failed to create dir: %s", path);
    else
        LOGI("created dir: %s", path);
}

// ── Load every .dll in a directory ───────────────────────────────────────────
static void load_dlls_from(const char* dir)
{
    DIR* d = opendir(dir);
    if (!d) { LOGI("dir not found (or empty): %s", dir); return; }

    void* domain = _domain_get();
    if (!domain) { LOGE("il2cpp_domain_get returned null"); closedir(d); return; }
    _thread_attach(domain);

    struct dirent* entry;
    while ((entry = readdir(d)) != nullptr) {
        const char* name = entry->d_name;
        size_t len = strlen(name);
        if (len < 5) continue;
        if (strcmp(name + len - 4, ".dll") != 0) continue;

        char full[512];
        snprintf(full, sizeof(full), "%s/%s", dir, name);
        LOGI("loading: %s", full);

        void* asm_ = _asm_load(domain, full);
        if (asm_)
            LOGI("  OK: %s", name);
        else
            LOGE("  FAIL: %s", name);
    }
    closedir(d);
}

// ── Main loader thread ────────────────────────────────────────────────────────
static void* loader_thread(void*)
{
    LOGI("ChimpLab loader started, waiting for il2cpp...");

    // wait up to 30s for il2cpp to be loaded by Unity
    for (int i = 0; i < 300; i++) {
        if (resolve_il2cpp()) break;
        usleep(100000); // 100ms
        if (i == 299) {
            LOGE("timed out waiting for il2cpp, giving up");
            return nullptr;
        }
    }

    // ensure folders exist
    mkdirs(BASE);
    mkdirs(MODS);
    mkdirs(PLUGINS);

    LOGI("loading plugins...");
    load_dlls_from(PLUGINS);

    LOGI("loading mods...");
    load_dlls_from(MODS);

    LOGI("ChimpLab loader done");
    return nullptr;
}

// ── Entry point (called by linker when .so is loaded) ────────────────────────
__attribute__((constructor))
static void on_load()
{
    pthread_t t;
    pthread_create(&t, nullptr, loader_thread, nullptr);
    pthread_detach(t);
}
