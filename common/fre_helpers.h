#ifndef WF_FRE_HELPERS_H
#define WF_FRE_HELPERS_H

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#if defined(__has_include) && __has_include("FlashRuntimeExtensions.h")
#include "FlashRuntimeExtensions.h"
#else
#include "fre_compat.h"
#endif

static inline void wf_get_exe_dir(char *buf, size_t cap) {
    DWORD n = GetModuleFileNameA(NULL, buf, (DWORD)cap);
    if (n == 0 || n >= cap) {
        strncpy(buf, ".", cap - 1);
        buf[cap - 1] = '\0';
        return;
    }
    char *slash = strrchr(buf, '\\');
    if (slash) *slash = '\0';
}

static inline void wf_log(const char *tag, const char *fmt, ...) {
    char dir[MAX_PATH];
    char path[MAX_PATH + 32];
    wf_get_exe_dir(dir, sizeof(dir));
    snprintf(path, sizeof(path), "%s\\wf_windows.log", dir);
    FILE *f = fopen(path, "a");
    if (!f) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    fprintf(f, "[%04u-%02u-%02u %02u:%02u:%02u.%03u] [%s] ",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, tag);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

static inline void wf_read_ini(const char *key, const char *def_val, char *out, size_t cap) {
    char dir[MAX_PATH];
    char path[MAX_PATH + 32];
    wf_get_exe_dir(dir, sizeof(dir));
    snprintf(path, sizeof(path), "%s\\starpoint.ini", dir);
    GetPrivateProfileStringA("starpoint", key, def_val, out, (DWORD)cap, path);
}

static inline FREObject fre_str(const char *s) {
    FREObject obj = NULL;
    if (!s) s = "";
    FRENewObjectFromUTF8((uint32_t)strlen(s), (const uint8_t *)s, &obj);
    return obj;
}

static inline FREObject fre_bool(int b) {
    FREObject obj = NULL;
    FRENewObjectFromBool((uint32_t)(b ? 1 : 0), &obj);
    return obj;
}

static inline FREObject fre_int(int32_t v) {
    FREObject obj = NULL;
    FRENewObjectFromInt32(v, &obj);
    return obj;
}

static inline FREObject fre_num(double v) {
    FREObject obj = NULL;
    FRENewObjectFromDouble(v, &obj);
    return obj;
}

static inline FREObject fre_vec_zero4(void) {
    FREObject vec = NULL;
    if (FRENewObject((const uint8_t *)"Vector.<Number>", 0, NULL, &vec, NULL) != FRE_OK || !vec) {
        return NULL;
    }
    FRESetArrayLength(vec, 4);
    for (uint32_t i = 0; i < 4; i++) {
        FRESetArrayElementAt(vec, i, fre_num(0.0));
    }
    return vec;
}

static inline char *fre_get_utf8_dup(FREObject obj) {
    uint32_t len = 0;
    const uint8_t *ptr = NULL;
    if (!obj) return NULL;
    if (FREGetObjectAsUTF8(obj, &len, &ptr) != FRE_OK || !ptr) return NULL;
    char *copy = (char *)malloc((size_t)len + 1);
    if (!copy) return NULL;
    memcpy(copy, ptr, len);
    copy[len] = '\0';
    return copy;
}

#endif
