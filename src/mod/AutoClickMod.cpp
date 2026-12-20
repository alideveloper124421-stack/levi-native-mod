// src/mod/AutoClickMod.cpp — v2: AChoreographer main-thread synthetic clicks + SDK JavaVM
#include "mod/KeyObserverMod.hpp"
#include <jni.h>
#include <android/choreographer.h>
#include <cstdio>
#include <chrono>

namespace {
JavaVM* g_vm = nullptr;
bool g_ready = false;
bool g_want = false;
AChoreographer* g_choreo = nullptr;
jobject g_decor = nullptr;
jmethodID g_dispatch = nullptr;
jclass g_me = nullptr;
jmethodID g_obtain = nullptr;
int g_cps = 10, g_hold = 40;
float g_lx = 0.f, g_ly = 0.f;

void A(const char* fmt, ...) {
    FILE* f = fopen("/sdcard/Download/autoclick_log.txt", "a");
    if (!f) return;
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
    fclose(f);
}
long long now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}
JNIEnv* main_env() {
    if (!g_vm) return nullptr;
    JNIEnv* e = nullptr;
    if (g_vm->GetEnv((void**)&e, JNI_VERSION_1_6) != JNI_OK) return nullptr;
    return e;
}
void on_down(long long, void*);
void on_up(long long, void*);

void on_up(long long, void*) {
    JNIEnv* e = main_env();
    if (!e || !g_ready) return;
    jobject up = e->CallStaticObjectMethod(g_me, g_obtain,
        (jlong)now_ms(), (jlong)now_ms(), 1, 0, g_lx, g_ly, 0);
    if (up) { e->CallBooleanMethod(g_decor, g_dispatch, up); e->DeleteLocalRef(up); }
    if (g_want) {
        int cps = g_cps < 1 ? 1 : (g_cps > 20 ? 20 : g_cps);
        long long gap = 1000 / cps - g_hold; if (gap < 5) gap = 5;
        AChoreographer_postFrameCallbackDelayed(g_choreo, on_down, nullptr, gap);
    }
}
void on_down(long long, void*) {
    JNIEnv* e = main_env();
    if (!e || !g_ready || !g_want) return;
    float x = g_lx, y = g_ly;
    if (x <= 0.f || y <= 0.f) {
        jclass vc = e->GetObjectClass(g_decor);
        jmethodID gw = e->GetMethodID(vc, "getWidth", "()I");
        jmethodID gh = e->GetMethodID(vc, "getHeight", "()I");
        x = e->CallIntMethod(g_decor, gw) * 0.5f;
        y = e->CallIntMethod(g_decor, gh) * 0.5f;
        g_lx = x; g_ly = y;
        A("click center: %.0f x %.0f\n", x, y);
    }
    jobject down = e->CallStaticObjectMethod(g_me, g_obtain,
        (jlong)now_ms(), (jlong)now_ms(), 0, 0, x, y, 0);
    if (down) { e->CallBooleanMethod(g_decor, g_dispatch, down); e->DeleteLocalRef(down); }
    AChoreographer_postFrameCallbackDelayed(g_choreo, on_up, nullptr, g_hold);
}
void on_init(long long, void*) {
    JNIEnv* e = main_env();
    if (!e) { A("init: no env\n"); return; }
    jclass at = e->FindClass("android/app/ActivityThread");
    if (!at || e->ExceptionCheck()) { e->ExceptionClear(); A("init: ActivityThread fail\n"); return; }
    jmethodID cur = e->GetStaticMethodID(at, "currentActivityThread", "()Landroid/app/ActivityThread;");
    jobject thr = cur ? e->CallStaticObjectMethod(at, cur) : nullptr;
    if (!thr) { A("init: no ActivityThread obj\n"); return; }
    jfieldID fid = e->GetFieldID(at, "mActivities", "Landroid/util/ArrayMap;");
    jobject map = fid ? e->GetObjectField(thr, fid) : nullptr;
    if (!map) { A("init: mActivities null\n"); return; }
    jclass mc = e->GetObjectClass(map);
    jmethodID vals = e->GetMethodID(mc, "values", "()Ljava/util/Collection;");
    jobject coll = vals ? e->CallObjectMethod(map, vals) : nullptr;
    if (!coll) { A("init: values null\n"); return; }
    jclass cc = e->GetObjectClass(coll);
    jmethodID toArray = e->GetMethodID(cc, "toArray", "()[Ljava/lang/Object;");
    jobjectArray arr = toArray ? (jobjectArray)e->CallObjectMethod(coll, toArray) : nullptr;
    jsize len = arr ? e->GetArrayLength(arr) : 0;
    jobject act = nullptr;
    for (jsize i = 0; i < len && !act; i++) {
        jobject rec = e->GetObjectArrayElement(arr, i);
        if (!rec) continue;
        jclass rc = e->GetObjectClass(rec);
        jfieldID af = e->GetFieldID(rc, "activity", "Landroid/app/Activity;");
        if (af) act = e->GetObjectField(rec, af);
    }
    if (!act) { A("init: no activity\n"); return; }
    jclass ac = e->GetObjectClass(act);
    jmethodID gwin = e->GetMethodID(ac, "getWindow", "()Landroid/view/Window;");
    jobject win = gwin ? e->CallObjectMethod(act, gwin) : nullptr;
    if (!win) { A("init: no window\n"); return; }
    jclass wc = e->GetObjectClass(win);
    jmethodID gdec = e->GetMethodID(wc, "getDecorView", "()Landroid/view/View;");
    jobject dv = gdec ? e->CallObjectMethod(win, gdec) : nullptr;
    if (!dv) { A("init: no decor\n"); return; }
    g_decor = e->NewGlobalRef(dv);
    jclass vc = e->GetObjectClass(g_decor);
    g_dispatch = e->GetMethodID(vc, "dispatchTouchEvent", "(Landroid/view/MotionEvent;)Z");
    g_me = (jclass)e->NewGlobalRef(e->FindClass("android/view/MotionEvent"));
    g_obtain = e->GetStaticMethodID(g_me, "obtain", "(JJIIFFI)Landroid/view/MotionEvent;");
    g_ready = g_decor && g_dispatch && g_me && g_obtain;
    A("init: ready=%d\n", (int)g_ready);
    if (g_ready && g_want) AChoreographer_postFrameCallback(g_choreo, on_down, nullptr);
}
} // namespace

extern "C" void glitch_ac_kick(bool active) {
    g_want = active;
    A("kick: want=%d ready=%d\n", (int)active, (int)g_ready);
    if (!g_vm) {
        try { g_vm = KeyObserverMod::instance().javaVm(); } catch (...) { return; }
    }
    if (!g_vm) { A("kick: vm null\n"); return; }
    if (!g_choreo) g_choreo = AChoreographer_getInstance();
    if (!g_choreo) { A("kick: choreo null (not main thread?)\n"); return; }
    if (!g_ready) { AChoreographer_postFrameCallback(g_choreo, on_init, nullptr); return; }
    if (g_want) AChoreographer_postFrameCallback(g_choreo, on_down, nullptr);
}
