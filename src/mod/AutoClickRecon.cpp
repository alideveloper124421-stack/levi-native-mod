// src/mod/AutoClickRecon.cpp — v2: crash-guarded injection-path discovery (read-only)
#include <jni.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <pthread.h>
#include <unistd.h>
#include <dlfcn.h>
#include <link.h>
#include <elf.h>
#include <setjmp.h>
#include <signal.h>
#include <set>
#include <string>
#include <vector>

namespace {
FILE* g_log = nullptr;
sigjmp_buf g_jb;
volatile sig_atomic_t g_guard = 0;

void segv(int s) {
    if (g_guard) { g_guard = 0; siglongjmp(g_jb, 1); }
    signal(s, SIG_DFL);
    raise(s);
}

void R(const char* fmt, ...) {
    if (!g_log) return;
    va_list ap; va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fflush(g_log);
}

typedef jint (*GetCreatedVMs)(JavaVM**, jsize, jsize*);

JavaVM* get_vm(const char** route) {
    GetCreatedVMs fn = (GetCreatedVMs)dlsym(RTLD_DEFAULT, "JNI_GetCreatedJavaVMs");
    if (fn) {
        JavaVM* vm = nullptr; jsize n = 0;
        if (fn(&vm, 1, &n) == JNI_OK && n >= 1 && vm) { *route = "RTLD_DEFAULT"; return vm; }
    }
    void* h = dlopen("libart.so", RTLD_NOW | RTLD_LOCAL);
    if (h) {
        fn = (GetCreatedVMs)dlsym(h, "JNI_GetCreatedJavaVMs");
        if (fn) { JavaVM* vm = nullptr; jsize n = 0; if (fn(&vm, 1, &n) == JNI_OK && n >= 1 && vm) { *route = "libart.so"; return vm; } }
    }
    h = dlopen("libopenjdkjvm.so", RTLD_NOW | RTLD_LOCAL);
    if (h) {
        fn = (GetCreatedVMs)dlsym(h, "JNI_GetCreatedJavaVMs");
        if (fn) { JavaVM* vm = nullptr; jsize n = 0; if (fn(&vm, 1, &n) == JNI_OK && n >= 1 && vm) { *route = "libopenjdkjvm.so"; return vm; } }
    }
    *route = "NONE";
    return nullptr;
}

jobject find_activity(JNIEnv* e) {
    jclass at = e->FindClass("android/app/ActivityThread");
    if (!at || e->ExceptionCheck()) { e->ExceptionClear(); R("  ActivityThread class: FAIL\n"); return nullptr; }
    jmethodID cur = e->GetStaticMethodID(at, "currentActivityThread", "()Landroid/app/ActivityThread;");
    if (!cur || e->ExceptionCheck()) { e->ExceptionClear(); R("  currentActivityThread(): FAIL\n"); return nullptr; }
    jobject thr = e->CallStaticObjectMethod(at, cur);
    if (!thr) { R("  currentActivityThread(): null\n"); return nullptr; }
    jfieldID fid = e->GetFieldID(at, "mActivities", "Landroid/util/ArrayMap;");
    if (!fid || e->ExceptionCheck()) { e->ExceptionClear(); R("  mActivities field: FAIL\n"); return nullptr; }
    jobject map = e->GetObjectField(thr, fid);
    if (!map) { R("  mActivities: null\n"); return nullptr; }
    jclass collCls = e->GetObjectClass(map);
    jmethodID values = e->GetMethodID(collCls, "values", "()Ljava/util/Collection;");
    if (!values || e->ExceptionCheck()) { e->ExceptionClear(); R("  values(): FAIL\n"); return nullptr; }
    jobject coll = e->CallObjectMethod(map, values);
    if (!coll) { R("  values(): null\n"); return nullptr; }
    jclass cc = e->GetObjectClass(coll);
    jmethodID toArray = e->GetMethodID(cc, "toArray", "()[Ljava/lang/Object;");
    if (!toArray) { e->ExceptionClear(); R("  toArray: FAIL\n"); return nullptr; }
    jobjectArray arr = (jobjectArray)e->CallObjectMethod(coll, toArray);
    jsize len = arr ? e->GetArrayLength(arr) : 0;
    R("  activity records: %d\n", (int)len);
    for (jsize i = 0; i < len; i++) {
        jobject rec = e->GetObjectArrayElement(arr, i);
        if (!rec) continue;
        jclass rc = e->GetObjectClass(rec);
        jfieldID actF = e->GetFieldID(rc, "activity", "Landroid/app/Activity;");
        if (!actF || e->ExceptionCheck()) { e->ExceptionClear(); continue; }
        jobject act = e->GetObjectField(rec, actF);
        if (act) return act;
    }
    return nullptr;
}

void probe_view(JNIEnv* e, jobject act) {
    jclass cls = e->GetObjectClass(act);
    jclass ccls = e->GetObjectClass(cls);
    jmethodID gn = e->GetMethodID(ccls, "getName", "()Ljava/lang/String;");
    if (gn) {
        jstring nm = (jstring)e->CallObjectMethod(cls, gn);
        const char* cn = nm ? e->GetStringUTFChars(nm, nullptr) : nullptr;
        R("  activity class: %s\n", cn ? cn : "?");
        if (cn) e->ReleaseStringUTFChars(nm, cn);
    }
    jmethodID gw = e->GetMethodID(cls, "getWindow", "()Landroid/view/Window;");
    if (!gw || e->ExceptionCheck()) { e->ExceptionClear(); R("  getWindow: FAIL\n"); return; }
    jobject win = e->CallObjectMethod(act, gw);
    if (!win) { R("  getWindow: null\n"); return; }
    jclass wcls = e->GetObjectClass(win);
    jmethodID gd = e->GetMethodID(wcls, "getDecorView", "()Landroid/view/View;");
    if (!gd || e->ExceptionCheck()) { e->ExceptionClear(); R("  getDecorView: FAIL\n"); return; }
    jobject dv = e->CallObjectMethod(win, gd);
    if (!dv) { R("  getDecorView: null\n"); return; }
    jclass vcls = e->GetObjectClass(dv);
    jmethodID mW = e->GetMethodID(vcls, "getWidth", "()I");
    jmethodID mH = e->GetMethodID(vcls, "getHeight", "()I");
    R("  decorView: OK  %dx%d\n", e->CallIntMethod(dv, mW), e->CallIntMethod(dv, mH));
}

bool want(const char* n) {
    return strstr(n, "ouch") || strstr(n, "ouse") || strstr(n, "nject") || strstr(n, "Input") || strstr(n, "input");
}

int phdr_cb(struct dl_phdr_info* info, size_t, void* data) {
    auto* out = (std::vector<std::string>*)data;
    if (!info->dlpi_name || !info->dlpi_name[0]) return 0;
    if (!strstr(info->dlpi_name, "minecraftpe") && !strstr(info->dlpi_name, "preloader") &&
        !strstr(info->dlpi_name, "levi") && !strstr(info->dlpi_name, "Levi")) return 0;
    R("  parsing: %s\n", info->dlpi_name);
    const ElfW(Dyn)* dyn = nullptr;
    for (int i = 0; i < (int)info->dlpi_phnum; i++)
        if (info->dlpi_phdr[i].p_type == PT_DYNAMIC)
            dyn = (const ElfW(Dyn)*)(info->dlpi_addr + info->dlpi_phdr[i].p_vaddr);
    if (!dyn) return 0;
    ElfW(Sym)* symtab = nullptr; char* strtab = nullptr; void* gh = nullptr;
    for (const ElfW(Dyn)* d = dyn; d->d_tag != DT_NULL; d++) {
        if (d->d_tag == DT_SYMTAB) symtab = (ElfW(Sym)*)d->d_un.d_ptr;
        else if (d->d_tag == DT_STRTAB) strtab = (char*)d->d_un.d_ptr;
        else if (d->d_tag == DT_GNU_HASH) gh = (void*)d->d_un.d_ptr;
    }
    if (!symtab || !strtab || !gh) { R("    (no symtab/strtab/gnu_hash)\n"); return 0; }
    auto* h = (uint32_t*)gh;
    uint32_t nbuckets = h[0], symoffset = h[1], bloom_size = h[2];
    if (nbuckets == 0 || nbuckets > 0x100000 || symoffset > 0x1000000 || bloom_size == 0 || bloom_size > 0x10000) {
        R("    (gnu_hash sanity fail)\n"); return 0;
    }
    uint32_t* buckets = h + 4 + (sizeof(ElfW(Addr)) / 4) * bloom_size;
    uint32_t* chains = buckets + nbuckets;
    std::set<uint32_t> idxs;
    for (uint32_t i = 0; i < symoffset; i++) idxs.insert(i);
    for (uint32_t b = 0; b < nbuckets; b++) {
        uint32_t i = buckets[b];
        if (i == 0 || i < symoffset) continue;
        uint32_t steps = 0;
        for (;;) {
            idxs.insert(i);
            uint32_t cidx = i - symoffset;
            if (cidx > 0xFFFFFF || steps++ > 0xFFFFFF) break;
            if (chains[cidx] & 1) break;
            i++;
        }
    }
    int added = 0;
    for (uint32_t i : idxs) {
        if (symtab[i].st_name) {
            const char* nm = strtab + symtab[i].st_name;
            if (want(nm)) { out->push_back(std::string(info->dlpi_name) + "  ->  " + nm); added++; }
        }
    }
    R("    symbols matched: %d\n", added);
    return 0;
}

void* recon_thread(void*) {
    sleep(25);
    g_log = fopen("/sdcard/Download/glitch_recon.txt", "w");
    if (!g_log) g_log = fopen("/storage/emulated/0/Download/glitch_recon.txt", "w");
    if (!g_log) return nullptr;
    R("=== GLITCH AUTOCLICK RECON v2 ===\n");
    const char* route = "NONE";
    JavaVM* vm = get_vm(&route);
    R("JVM route: %s (vm=%p)\n", route, (void*)vm);
    JNIEnv* e = nullptr; bool attached = false;
    if (vm) {
        if (vm->GetEnv((void**)&e, JNI_VERSION_1_6) != JNI_OK) {
            if (vm->AttachCurrentThread(&e, nullptr) == JNI_OK) attached = true; else e = nullptr;
        }
    }
    R("JNIEnv: %s\n", e ? "OK" : "FAIL");
    if (e) {
        for (int a = 0; a < 6; a++) {
            jobject act = find_activity(e);
            if (act) { R("activity found (probe %d):\n", a); probe_view(e, act); break; }
            R("activity probe %d: none yet\n", a);
            sleep(5);
        }
    }
    std::vector<std::string> syms;
    R("symbol scan start...\n");
    g_guard = 1;
    if (sigsetjmp(g_jb, 1) == 0) {
        dl_iterate_phdr(phdr_cb, &syms);
    } else {
        R("!! fault during symbol scan — aborted (game safe)\n");
    }
    g_guard = 0;
    R("input-related dynamic symbols: %zu\n", syms.size());
    size_t shown = 0;
    for (auto& s : syms) if (shown++ < 120) R("  %s\n", s.c_str());
    R("=== RECON DONE ===\n");
    fclose(g_log); g_log = nullptr;
    if (attached && vm) vm->DetachCurrentThread();
    return nullptr;
}

__attribute__((constructor)) static void recon_init() {
    struct sigaction sa; memset(&sa, 0, sizeof sa);
    sa.sa_handler = segv;
    sigaction(SIGSEGV, &sa, nullptr);
    sigaction(SIGBUS, &sa, nullptr);
    pthread_t t;
    if (pthread_create(&t, nullptr, recon_thread, nullptr) == 0) pthread_detach(t);
}
} // namespace
