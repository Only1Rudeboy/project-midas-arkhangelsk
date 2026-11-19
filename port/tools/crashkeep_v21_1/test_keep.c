/* Runs the real crash-keep block of port/src/main.c (keep_block.c) with
 * Windows shims, as several "processes" (fork) against one Data/Logs tree. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <dirent.h>

typedef struct { unsigned short wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; } SYSTEMTIME;
static int s_sec = 7;
static void GetLocalTime(SYSTEMTIME *t) { memset(t, 0, sizeof *t); t->wYear = 2026; t->wMonth = 11; t->wDay = 11; t->wHour = 6; t->wMinute = 38; t->wSecond = (unsigned short)s_sec; }
static int _mkdir(const char *p) { return mkdir(p, 0755); }

static char sRoot[1024];
const char *portRootPath(const char *name)
{
    static char path[1200];
    snprintf(path, sizeof(path), "%s%s", sRoot, name);
    return path;
}
const char *portLogPath(const char *name)
{
    static char path[1200];
    mkdir(portRootPath("Data"), 0755);
    mkdir(portRootPath("Data/Logs"), 0755);
    snprintf(path, sizeof(path), "%sData/Logs/%s", sRoot, name);
    return path;
}

#include "keep_block.c"

static int fails, passes;
static void check(int ok, const char *what) { if (ok) passes++; else { fails++; printf("FAIL %s\n", what); } }

static char *slurp(const char *rel)
{
    char p[1300]; FILE *f; long n; char *b;
    snprintf(p, sizeof p, "%sData/Logs/%s", sRoot, rel);
    f = fopen(p, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    b = calloc(1, (size_t)n + 1); if (fread(b, 1, (size_t)n, f) != (size_t)n) { /* short read */ }
    fclose(f); return b;
}
static int count_lines(const char *s) { int n = 0; for (; s && *s; s++) n += *s == '\n'; return n; }
static int count_kept(void)
{
    char p[1300]; DIR *d; struct dirent *e; int n = 0;
    snprintf(p, sizeof p, "%sData/Logs/crashes", sRoot);
    d = opendir(p); if (!d) return 0;
    while ((e = readdir(d)) != NULL) if (strncmp(e->d_name, "crash_", 6) == 0) n++;
    closedir(d); return n;
}

/* one game process: run log with nlines lines, then a crash dump (or only first-chance lines) */
static void process(int nlines, int crash, const char *tag)
{
    pid_t pid = fork();
    if (pid == 0) {
        FILE *log;
        int i;
        freopen(portLogPath("ge_direct.log"), "w", stderr);
        setvbuf(stderr, NULL, _IONBF, 0);
        sDirectLogActive = 1;
        for (i = 0; i < nlines; i++) fprintf(stderr, "ge: %s run line %d\n", tag, i);
        sCrashFirstChance = 1;
        crashPrintf("ge: AV(first-chance) READ 0x90275ca0 eip=0x100b5b56 frame=10847 (%s)\n", tag);
        sCrashFirstChance = 0;
        if (crash) {
            crashPrintf("\nge: EXCEPTION 0xc0000005 (%s)\n", tag);
            crashPrintf("  READ of address 0x90275ca0 at eip 0x100b5b56\n");
            fflush(NULL);
            crashKeepDirectTail();
        }
        (void)log;
        _exit(0);
    }
    waitpid(pid, NULL, 0);
}

int main(int argc, char **argv)
{
    char *s, *t;
    snprintf(sRoot, sizeof sRoot, "%s", argc > 1 ? argv[1] : "./");

    /* 1) a first-chance AV that is then handled: crash.log only, no kept file */
    process(10, 0, "handled");
    check(count_kept() == 0, "first-chance only: no kept crash file");
    s = slurp("crash.log");
    check(s && strstr(s, "first-chance") != NULL, "first-chance line in crash.log");
    free(s);

    /* 2) a real crash with 1200 run-log lines */
    process(1200, 1, "caverns");
    check(count_kept() == 2, "crash 1: crash file + run-log tail");
    s = slurp("crashes/crash_2026-11-11_06-38-07.log");
    check(s && strstr(s, "first-chance") && strstr(s, "EXCEPTION 0xc0000005 (caverns)") && strstr(s, "crash kept as"), "crash 1 kept file holds the first-chance line, the dump and the note");
    free(s);
    t = slurp("crashes/crash_2026-11-11_06-38-07_ge_direct.log");
    check(t != NULL && count_lines(t) == 500, "run-log tail is 500 lines");
    check(t && strstr(t, "READ of address 0x90275ca0") != NULL, "tail ends with the dump");
    check(t && strstr(t, "caverns run line 1199") != NULL && strstr(t, "caverns run line 600\n") == NULL, "tail is the end of the run log");
    free(t);

    /* 3) a second crash in the same second: own file, nothing overwritten */
    process(30, 1, "control");
    check(count_kept() == 4, "crash 2 (same second): two more files");
    s = slurp("crashes/crash_2026-11-11_06-38-07.log");
    check(s && strstr(s, "(caverns)") && !strstr(s, "(control)"), "crash 1 file untouched");
    free(s);
    s = slurp("crashes/crash_2026-11-11_06-38-07_2.log");
    check(s && strstr(s, "(control)"), "crash 2 in _2 file");
    free(s);
    t = slurp("crashes/crash_2026-11-11_06-38-07_2_ge_direct.log");
    check(t && count_lines(t) == 30 + 1 + 2 + 1 && strstr(t, "control run line 0\n"), "short run log copied whole");
    free(t);
    s = slurp("crash.log");
    check(s && strstr(s, "(control)") && !strstr(s, "(caverns)"), "crash.log = latest crash");
    free(s);

    /* 4) a later crash: new stamp */
    s_sec = 9;
    process(5, 1, "later");
    check(count_kept() == 6, "crash 3: new stamp");
    s = slurp("crashes/crash_2026-11-11_06-38-09.log");
    check(s && strstr(s, "(later)"), "crash 3 file");
    free(s);

    printf("%s crashkeep_v21_1: %d checks, %d failed\n", fails ? "FAIL" : "PASS", passes + fails, fails);
    return fails ? 1 : 0;
}
