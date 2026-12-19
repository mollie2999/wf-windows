#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    LPCWSTR type;
    LPWSTR  name;
    WORD    lang;
} del_entry_t;

static del_entry_t g_dels[256];
static int g_del_count = 0;

static BOOL CALLBACK enum_lang_cb(HMODULE mod, LPCWSTR type, LPCWSTR name, WORD lang, LONG_PTR lp) {
    (void)mod; (void)lp;
    if (g_del_count >= 256) return FALSE;
    g_dels[g_del_count].type = type;
    if (IS_INTRESOURCE(name)) {
        g_dels[g_del_count].name = (LPWSTR)name;
    } else {
        size_t n = wcslen(name) + 1;
        LPWSTR copy = (LPWSTR)malloc(n * sizeof(WCHAR));
        if (!copy) return FALSE;
        wcscpy(copy, name);
        g_dels[g_del_count].name = copy;
    }
    g_dels[g_del_count].lang = lang;
    g_del_count++;
    return TRUE;
}

static BOOL CALLBACK enum_name_cb(HMODULE mod, LPCWSTR type, LPWSTR name, LONG_PTR lp) {
    (void)lp;
    EnumResourceLanguagesW(mod, type, name, enum_lang_cb, 0);
    return TRUE;
}

typedef struct {
    HANDLE hUpd;
    int copied;
} copy_ctx_t;

static BOOL CALLBACK copy_lang_cb(HMODULE mod, LPCWSTR type, LPCWSTR name, WORD lang, LONG_PTR lp) {
    copy_ctx_t *ctx = (copy_ctx_t *)lp;
    HRSRC hr = FindResourceExW(mod, type, name, lang);
    if (!hr) return TRUE;
    HGLOBAL hg = LoadResource(mod, hr);
    if (!hg) return TRUE;
    LPVOID data = LockResource(hg);
    DWORD sz = SizeofResource(mod, hr);
    if (!data || sz == 0) return TRUE;
    if (UpdateResourceW(ctx->hUpd, type, name, lang, data, sz)) {
        ctx->copied++;
    } else {
        fwprintf(stderr, L"UpdateResourceW failed err=%lu\n", GetLastError());
    }
    return TRUE;
}

static BOOL CALLBACK copy_name_cb(HMODULE mod, LPCWSTR type, LPWSTR name, LONG_PTR lp) {
    EnumResourceLanguagesW(mod, type, name, copy_lang_cb, lp);
    return TRUE;
}

int wmain(int argc, wchar_t **argv) {
    if (argc != 3) {
        fwprintf(stderr, L"usage: patch_exe_res <target.exe> <source_res.dll>\n");
        return 1;
    }
    LPCWSTR target = argv[1];
    LPCWSTR src_dll = argv[2];
    LPCWSTR types[3] = { RT_ICON, RT_GROUP_ICON, RT_VERSION };

    /* 1. Collect existing icon/version resources in target so we replace cleanly. */
    HMODULE hTgt = LoadLibraryExW(target, NULL, LOAD_LIBRARY_AS_DATAFILE);
    if (!hTgt) {
        fwprintf(stderr, L"LoadLibraryExW(target) failed err=%lu\n", GetLastError());
        return 2;
    }
    for (int i = 0; i < 3; i++) {
        EnumResourceNamesW(hTgt, types[i], enum_name_cb, 0);
    }
    FreeLibrary(hTgt);
    wprintf(L"Found %d existing icon/version resources to remove\n", g_del_count);

    /* 2. Open resource DLL. */
    HMODULE hSrc = LoadLibraryExW(src_dll, NULL, LOAD_LIBRARY_AS_DATAFILE);
    if (!hSrc) {
        fwprintf(stderr, L"LoadLibraryExW(src_dll) failed err=%lu\n", GetLastError());
        return 3;
    }

    /* 3. Update target PE resources. */
    HANDLE hUpd = BeginUpdateResourceW(target, FALSE);
    if (!hUpd) {
        fwprintf(stderr, L"BeginUpdateResourceW failed err=%lu\n", GetLastError());
        FreeLibrary(hSrc);
        return 4;
    }
    for (int i = 0; i < g_del_count; i++) {
        UpdateResourceW(hUpd, g_dels[i].type, g_dels[i].name, g_dels[i].lang, NULL, 0);
        if (!IS_INTRESOURCE(g_dels[i].name)) free(g_dels[i].name);
    }
    copy_ctx_t ctx = { hUpd, 0 };
    for (int i = 0; i < 3; i++) {
        EnumResourceNamesW(hSrc, types[i], copy_name_cb, (LONG_PTR)&ctx);
    }
    FreeLibrary(hSrc);

    if (!EndUpdateResourceW(hUpd, FALSE)) {
        fwprintf(stderr, L"EndUpdateResourceW failed err=%lu\n", GetLastError());
        return 5;
    }
    wprintf(L"Copied %d resources (RT_ICON/RT_GROUP_ICON/RT_VERSION) OK!\n", ctx.copied);
    return ctx.copied > 0 ? 0 : 6;
}
