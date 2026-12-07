#pragma once
#include <cstdint>
#include <cstddef>
typedef int32_t  jint;
typedef unsigned char jboolean;
typedef int8_t   jbyte;
typedef void*    jobject;
typedef void*    jclass;
typedef void*    jstring;
typedef void*    jmethodID;
typedef void*    jfieldID;
struct JavaVM {
    jint GetEnv(void**, jint);
    jint AttachCurrentThread(void**, void*);
    jint DetachCurrentThread();
};
struct JNIEnv {
    const char* GetStringUTFChars(jstring, jboolean*);
    void        ReleaseStringUTFChars(jstring, const char*);
    jstring     NewStringUTF(const char*);
    jclass      FindClass(const char*);
    jclass      GetObjectClass(jobject);
    jmethodID   GetMethodID(jclass, const char*, const char*);
    jmethodID   GetStaticMethodID(jclass, const char*, const char*);
    jobject     CallObjectMethod(jobject, jmethodID, ...);
    jobject     CallStaticObjectMethod(jclass, jmethodID, ...);
    jint        GetJavaVM(JavaVM**);
};
#define JNI_FALSE 0
#define JNI_TRUE 1
#define JNI_VERSION_1_6 0x00010006
#define JNIEXPORT
#define JNICALL
