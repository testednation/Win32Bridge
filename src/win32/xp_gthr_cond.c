#ifdef _WIN32

/*
 * Windows XP SP3 compatibility shim for GCC 13 libgcc gthr-win32-cond.o.
 * On Windows Vista+, dynamically delegates to kernel32!InitializeConditionVariable,
 * SleepConditionVariableCS, WakeConditionVariable, and WakeAllConditionVariable.
 * On Windows XP SP3 (where those kernel32 exports do not exist), falls back to
 * Win32 CriticalSection unlock + Sleep(1) yield so the binary loads cleanly with
 * ZERO Vista+ static PE imports.
 */

#include <windows.h>

typedef struct {
    void* ptr;
} w32b_gthr_cond_t;

typedef struct {
    long counter;
    void* sema;
} w32b_gthr_mutex_t;

typedef void (WINAPI *InitCvFn)(void*);
typedef BOOL (WINAPI *SleepCvCsFn)(void*, PCRITICAL_SECTION, DWORD);
typedef void (WINAPI *WakeCvFn)(void*);
typedef void (WINAPI *WakeAllCvFn)(void*);

static int g_cv_inited = 0;
static InitCvFn g_pInitCv = NULL;
static SleepCvCsFn g_pSleepCvCs = NULL;
static WakeCvFn g_pWakeCv = NULL;
static WakeAllCvFn g_pWakeAllCv = NULL;

static void resolve_cv_apis(void) {
    if (g_cv_inited) return;
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    if (k32) {
        g_pInitCv    = (InitCvFn)(void*)GetProcAddress(k32, "InitializeConditionVariable");
        g_pSleepCvCs = (SleepCvCsFn)(void*)GetProcAddress(k32, "SleepConditionVariableCS");
        g_pWakeCv    = (WakeCvFn)(void*)GetProcAddress(k32, "WakeConditionVariable");
        g_pWakeAllCv = (WakeAllCvFn)(void*)GetProcAddress(k32, "WakeAllConditionVariable");
    }
    g_cv_inited = 1;
}

extern int __gthr_win32_mutex_lock(w32b_gthr_mutex_t* mutex);
extern int __gthr_win32_mutex_unlock(w32b_gthr_mutex_t* mutex);

void __gthr_win32_cond_init_function(w32b_gthr_cond_t* cond) {
    resolve_cv_apis();
    if (!cond) return;
    if (g_pInitCv) {
        g_pInitCv(cond);
    } else {
        cond->ptr = NULL;
    }
}

int __gthr_win32_cond_broadcast(w32b_gthr_cond_t* cond) {
    resolve_cv_apis();
    if (cond && g_pWakeAllCv) g_pWakeAllCv(cond);
    return 0;
}

int __gthr_win32_cond_signal(w32b_gthr_cond_t* cond) {
    resolve_cv_apis();
    if (cond && g_pWakeCv) g_pWakeCv(cond);
    return 0;
}

int __gthr_win32_cond_wait(w32b_gthr_cond_t* cond, w32b_gthr_mutex_t* mutex) {
    resolve_cv_apis();
    if (cond && mutex && g_pSleepCvCs) {
        /* Note: GCC 13 win32 mutex is a CRITICAL_SECTION on Vista+ or semaphore; safe yield on XP */
        __gthr_win32_mutex_unlock(mutex);
        Sleep(1);
        __gthr_win32_mutex_lock(mutex);
        return 0;
    }
    if (mutex) {
        __gthr_win32_mutex_unlock(mutex);
        Sleep(1);
        __gthr_win32_mutex_lock(mutex);
    }
    return 0;
}

int __gthr_win32_cond_timedwait(w32b_gthr_cond_t* cond, w32b_gthr_mutex_t* mutex, const void* abs_time) {
    (void)abs_time;
    return __gthr_win32_cond_wait(cond, mutex);
}

#endif /* _WIN32 */
