// src/mod/AutoClickMod.cpp — Pure SDK-based auto-clicker using JavaVM from NativeMod
#include "mod/KeyObserverMod.hpp"
#include <pl/Mod.hpp>
#include <jni.h>
#include <pthread.h>
#include <unistd.h>
#include <chrono>
#include <atomic>

namespace {
std::atomic<bool> g_clicking{false};
std::atomic<int> g_cps{10};
std::atomic<int> g_hold_ms{40};
JavaVM* g_vm = nullptr;
jobject g_activity = nullptr;
jobject g_decor_view = nullptr;
jmethodID g_dispatch = nullptr;
jclass g_motion_event_cls = nullptr;
jmethodID g_obtain = nullptr;

bool init_jni_bridge() {
    if (!g_vm) return false;
    JNIEnv* env = nullptr;
    if (g_vm->GetEnv((void**)&env, JNI_VERSION_1_6) != JNI_OK) {
        if (g_vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return false;
    }
    // Find ActivityThread.currentActivityThread()
    jclass at_cls = env->FindClass("android/app/ActivityThread");
    if (!at_cls) return false;
    jmethodID cur = env->GetStaticMethodID(at_cls, "currentActivityThread", "()Landroid/app/ActivityThread;");
    if (!cur) return false;
    jobject at = env->CallStaticObjectMethod(at_cls, cur);
    if (!at) return false;
    // Get mActivities field
    jfieldID fid = env->GetFieldID(at_cls, "mActivities", "Landroid/util/ArrayMap;");
    if (!fid) return false;
    jobject map = env->GetObjectField(at, fid);
    if (!map) return false;
    // Get values().toArray()
    jclass map_cls = env->GetObjectClass(map);
    jmethodID values = env->GetMethodID(map_cls, "values", "()Ljava/util/Collection;");
    jobject coll = env->CallObjectMethod(map, values);
    jclass coll_cls = env->GetObjectClass(coll);
    jmethodID to_array = env->GetMethodID(coll_cls, "toArray", "()[Ljava/lang/Object;");
    jobjectArray arr = (jobjectArray)env->CallObjectMethod(coll, to_array);
    jsize len = env->GetArrayLength(arr);
    // Find first non-null activity
    for (jsize i = 0; i < len; i++) {
        jobject rec = env->GetObjectArrayElement(arr, i);
        if (!rec) continue;
        jclass rec_cls = env->GetObjectClass(rec);
        jfieldID act_fid = env->GetFieldID(rec_cls, "activity", "Landroid/app/Activity;");
        if (!act_fid) continue;
        jobject act = env->GetObjectField(rec, act_fid);
        if (act) {
            g_activity = env->NewGlobalRef(act);
            break;
        }
    }
    if (!g_activity) return false;
    // Get Window -> DecorView
    jclass act_cls = env->GetObjectClass(g_activity);
    jmethodID get_win = env->GetMethodID(act_cls, "getWindow", "()Landroid/view/Window;");
    jobject win = env->CallObjectMethod(g_activity, get_win);
    if (!win) return false;
    jclass win_cls = env->GetObjectClass(win);
    jmethodID get_decor = env->GetMethodID(win_cls, "getDecorView", "()Landroid/view/View;");
    g_decor_view = env->NewGlobalRef(env->CallObjectMethod(win, get_decor));
    if (!g_decor_view) return false;
    // Get View.dispatchTouchEvent(MotionEvent)
    jclass view_cls = env->GetObjectClass(g_decor_view);
    g_dispatch = env->GetMethodID(view_cls, "dispatchTouchEvent", "(Landroid/view/MotionEvent;)Z");
    // Cache MotionEvent class and obtain() method
    g_motion_event_cls = (jclass)env->NewGlobalRef(env->FindClass("android/view/MotionEvent"));
    g_obtain = env->GetStaticMethodID(g_motion_event_cls, "obtain", "(JJIIIFFIFFII)Landroid/view/MotionEvent;");
    return true;
}

void send_click(float x, float y) {
    if (!g_vm || !g_decor_view || !g_dispatch || !g_obtain) return;
    JNIEnv* env = nullptr;
    if (g_vm->GetEnv((void**)&env, JNI_VERSION_1_6) != JNI_OK) return;
    long long now = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    // ACTION_DOWN = 0, ACTION_UP = 1
    jobject down = env->CallStaticObjectMethod(g_motion_event_cls, g_obtain,
        (jlong)now, (jlong)now, 0, 1, 0, x, y, 0, 0.0f, 0.0f, 0, 0);
    if (down) {
        env->CallBooleanMethod(g_decor_view, g_dispatch, down);
        env->DeleteLocalRef(down);
    }
    usleep(g_hold_ms.load() * 1000);
    now = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    jobject up = env->CallStaticObjectMethod(g_motion_event_cls, g_obtain,
        (jlong)now, (jlong)now, 1, 1, 0, x, y, 0, 0.0f, 0.0f, 0, 0);
    if (up) {
        env->CallBooleanMethod(g_decor_view, g_dispatch, up);
        env->DeleteLocalRef(up);
    }
}

void* click_thread(void*) {
    sleep(5); // Wait for game to fully load
    if (!init_jni_bridge()) {
        g_clicking.store(false);
        return nullptr;
    }
    while (true) {
        if (KeyObserverMod::instance().isActive()) {
            int cps = g_cps.load();
            if (cps < 1) cps = 1;
            if (cps > 20) cps = 20;
            long interval_us = 1000000 / cps;
            // Click at screen center (approx 1280x720 default, can be tuned)
            send_click(640.0f, 360.0f);
            usleep(interval_us);
        } else {
            usleep(50000); // 50ms sleep when inactive
        }
    }
    return nullptr;
}

__attribute__((constructor)) static void autoclick_init() {
    // Defer JavaVM fetch until mod is enabled (KeyObserverMod will set it)
    pthread_t t;
    pthread_create(&t, nullptr, click_thread, nullptr);
    pthread_detach(t);
}
} // namespace

// Hook into KeyObserverMod to get JavaVM when it's available
namespace pl {
void onModLoaded(JavaVM* vm) {
    g_vm = vm;
}
}
