/* port_b3check_sys.c - Bunker 3 self-check: the few OS calls (environment, folders, clock, the hard-timeout
 * watchdog thread, the last-resort exit). Kept apart from port_b3check.c so <windows.h> never meets the game
 * headers. Only called while the self-check is on (--b3check / GE_B3CHECK). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#else
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

void b3sSetEnv(const char *name, const char *value)
{
    char buf[512];
    int len = snprintf(buf, sizeof(buf), "%s=%s", name, value);
#ifdef _WIN32
    if (len > 0 && len < (int) sizeof(buf)) {   /* _putenv keeps its argument: give it a copy that lives for the whole run */
        size_t n = (size_t) len + 1;
        char *keep = (char *) malloc(n);
        if (keep != NULL) { memcpy(keep, buf, n); _putenv(keep); }
    }
    SetEnvironmentVariableA(name, value);   /* SDL_getenv reads the OS block on Windows */
#else
    (void) len;
    setenv(name, value, 1);
#endif
}

int b3sHasEnv(const char *name)
{
    const char *e = getenv(name);
    return e != NULL && e[0] != '\0';
}

void b3sMkdir(const char *path)
{
#ifdef _WIN32
    _mkdir(path);
#else
    mkdir(path, 0755);
#endif
}

/* local time "YYYY-MM-DD_HH-MM-SS" */
void b3sTimestamp(char *dst, int cap)
{
    time_t t = time(NULL);
    struct tm *lt = localtime(&t);
    if (lt == NULL) { snprintf(dst, cap, "run_%ld", (long) t); return; }
    strftime(dst, cap, "%Y-%m-%d_%H-%M-%S", lt);
}

/* ISO 8601 local time with offset, for the summary */
void b3sIsoNow(char *dst, int cap)
{
    time_t t = time(NULL);
    struct tm *lt = localtime(&t);
    if (lt == NULL) { snprintf(dst, cap, "%ld", (long) t); return; }
    strftime(dst, cap, "%Y-%m-%dT%H:%M:%S%z", lt);
}

unsigned long long b3sNowMs(void)
{
#ifdef _WIN32
    return (unsigned long long) GetTickCount64();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned long long) ts.tv_sec * 1000ull + (unsigned long long) ts.tv_nsec / 1000000ull;
#endif
}

void b3sExitNow(int code)
{
    fflush(NULL);
#ifdef _WIN32
    TerminateProcess(GetCurrentProcess(), (UINT) code);
#endif
    _exit(code);
}

/* Watchdog: after `seconds` it calls soft() (asks the game to write the summary and quit), and if the
 * process is still alive `grace` seconds later it calls hard() and ends the process with exit code 4. */
static int s_wdSec, s_wdGrace;
static void (*s_wdSoft)(void);
static void (*s_wdHard)(void);
static void b3sWatch(void)
{
    unsigned long long t0 = b3sNowMs();
    while (b3sNowMs() - t0 < (unsigned long long) s_wdSec * 1000ull) {
#ifdef _WIN32
        Sleep(500);
#else
        usleep(500000);
#endif
    }
    if (s_wdSoft) s_wdSoft();
    t0 = b3sNowMs();
    while (b3sNowMs() - t0 < (unsigned long long) s_wdGrace * 1000ull) {
#ifdef _WIN32
        Sleep(500);
#else
        usleep(500000);
#endif
    }
    if (s_wdHard) s_wdHard();
    b3sExitNow(4);
}
#ifdef _WIN32
static DWORD WINAPI b3sWatchThread(LPVOID arg) { (void) arg; b3sWatch(); return 0; }
#else
static void *b3sWatchThread(void *arg) { (void) arg; b3sWatch(); return NULL; }
#endif
int b3sStartWatchdog(int seconds, int grace, void (*soft)(void), void (*hard)(void))
{
    s_wdSec = seconds; s_wdGrace = grace; s_wdSoft = soft; s_wdHard = hard;
#ifdef _WIN32
    {
        HANDLE th = CreateThread(NULL, 0, b3sWatchThread, NULL, 0, NULL);
        if (th == NULL) return 0;
        CloseHandle(th);
        return 1;
    }
#else
    {
        pthread_t th;
        if (pthread_create(&th, NULL, b3sWatchThread, NULL) != 0) return 0;
        pthread_detach(th);
        return 1;
    }
#endif
}
