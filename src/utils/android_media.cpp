#include "utils/MediaScan.hpp"

#ifdef GEODE_IS_ANDROID

#include <Geode/Geode.hpp>
#include <Geode/cocos/platform/android/jni/JniHelper.h>
#include <jni.h>

using namespace geode::prelude;

namespace media {

namespace {

void releaseAll(JNIEnv* env, std::initializer_list<jobject> refs) {
    for (auto* ref : refs) {
        if (ref) env->DeleteLocalRef(ref);
    }
}

struct DetachGuard {
    JavaVM* vm;
    bool attached;
    ~DetachGuard() {
        if (attached) vm->DetachCurrentThread();
    }
};

}

void triggerMediaScan(std::string const& path) {
    JavaVM* vm = cocos2d::JniHelper::getJavaVM();
    if (!vm) {
        geode::log::error("Failed to get JavaVM for media scan");
        return;
    }

    JNIEnv* env = nullptr;
    bool attached = false;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK) {
            geode::log::error("Failed to attach thread for media scan");
            return;
        }
        attached = true;
    }
    DetachGuard detach{vm, attached};

    auto fail = [&](char const* msg, std::initializer_list<jobject> refs) {
        geode::log::error("{}", msg);
        env->ExceptionClear();
        releaseAll(env, refs);
    };

    jclass activityThreadClass = env->FindClass("android/app/ActivityThread");
    if (!activityThreadClass) {
        fail("Failed to find ActivityThread class", {});
        return;
    }

    jmethodID currentActivityThreadMethod =
        env->GetStaticMethodID(activityThreadClass, "currentActivityThread", "()Landroid/app/ActivityThread;");
    if (!currentActivityThreadMethod) {
        fail("Failed to get currentActivityThread method", {activityThreadClass});
        return;
    }

    jobject activityThread = env->CallStaticObjectMethod(activityThreadClass, currentActivityThreadMethod);
    if (!activityThread) {
        fail("Failed to get current activity thread", {activityThreadClass});
        return;
    }

    jmethodID getApplicationMethod =
        env->GetMethodID(activityThreadClass, "getApplication", "()Landroid/app/Application;");
    if (!getApplicationMethod) {
        fail("Failed to get getApplication method", {activityThread, activityThreadClass});
        return;
    }

    jobject application = env->CallObjectMethod(activityThread, getApplicationMethod);
    if (!application) {
        fail("Failed to get application", {activityThread, activityThreadClass});
        return;
    }

    jclass mediaScannerClass = env->FindClass("android/media/MediaScannerConnection");
    if (!mediaScannerClass) {
        fail("Failed to find MediaScannerConnection class",
            {application, activityThread, activityThreadClass});
        return;
    }

    jmethodID scanFileMethod =
        env->GetStaticMethodID(mediaScannerClass, "scanFile",
                               "(Landroid/content/Context;[Ljava/lang/String;[Ljava/lang/String;"
                               "Landroid/media/MediaScannerConnection$OnScanCompletedListener;)V");
    if (!scanFileMethod) {
        fail("Failed to get scanFile method",
            {mediaScannerClass, application, activityThread, activityThreadClass});
        return;
    }

    jclass stringClass = env->FindClass("java/lang/String");
    if (!stringClass) {
        fail("Failed to find String class",
            {mediaScannerClass, application, activityThread, activityThreadClass});
        return;
    }

    jstring pathStr = env->NewStringUTF(path.c_str());
    jobjectArray pathArray = env->NewObjectArray(1, stringClass, pathStr);
    if (!pathArray) {
        fail("Failed to allocate path array for media scan",
            {pathStr, stringClass, mediaScannerClass, application, activityThread, activityThreadClass});
        return;
    }

    env->CallStaticVoidMethod(mediaScannerClass, scanFileMethod, application, pathArray, nullptr, nullptr);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        geode::log::error("MediaScannerConnection.scanFile threw an exception");
    }

    releaseAll(env, {pathArray, pathStr, stringClass, mediaScannerClass, application, activityThread,
                     activityThreadClass});
}

}

#endif
