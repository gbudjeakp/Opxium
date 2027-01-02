#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#else
#define _DEFAULT_SOURCE
#endif
#define _CRT_RAND_S   // Windows: rand_s
#include "platform.h"
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <direct.h>
#include <io.h>

static void use_slashes(char* path) {
    for (; *path; path++) if (*path == '\\') *path = '/';
}

bool opx_platform_program(char* out, size_t capacity) {
    DWORD n = GetModuleFileNameA(NULL, out, (DWORD)capacity);
    if (n == 0 || n >= capacity) return false;
    use_slashes(out);
    return true;
}

bool opx_platform_data_dir(char* out, size_t capacity) {
    const char* data = getenv("APPDATA");
    if (!data || !*data) return false;
    int n = snprintf(out, capacity, "%s", data);
    if (n < 0 || (size_t)n >= capacity) return false;
    use_slashes(out);
    return true;
}

bool opx_platform_make_dir(const char* path) { return _mkdir(path) == 0 || errno == EEXIST; }

bool opx_platform_replace(const char* from, const char* to) {
    // A virus scanner can hold a file that was just written for a moment
    for (int i = 0; i < 10; i++) {
        if (MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
        DWORD why = GetLastError();
        if (why != ERROR_ACCESS_DENIED && why != ERROR_SHARING_VIOLATION) break;
        Sleep(10);
    }
    errno = EACCES;
    return false;
}

bool opx_platform_flush(FILE* f) { return fflush(f) == 0 && _commit(_fileno(f)) == 0; }

uint64_t opx_platform_changed(const char* path) {
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &data)) return 0;
    return (uint64_t)data.ftLastWriteTime.dwHighDateTime << 32 | data.ftLastWriteTime.dwLowDateTime;
}

bool opx_platform_pad_in_x_mode(void) { return false; }

void opx_platform_alert(const char* title, const char* text) { MessageBoxA(NULL, text, title, MB_OK | MB_ICONERROR); }

void opx_platform_say(const char* text) {
    static PROCESS_INFORMATION saying;
    if (saying.hProcess) {
        TerminateProcess(saying.hProcess, 0);
        CloseHandle(saying.hProcess);
        CloseHandle(saying.hThread);
        memset(&saying, 0, sizeof(saying));
    }
    // The words go over as a variable, never as a part of the command
    WCHAR wide[1024];
    if (MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, 1024) == 0) return;
    SetEnvironmentVariableW(L"OPXIUM_SAY", wide);
    WCHAR command[] = L"powershell.exe -NoProfile -NonInteractive -Command \"Add-Type -AssemblyName System.Speech; "
                      L"(New-Object System.Speech.Synthesis.SpeechSynthesizer).Speak($env:OPXIUM_SAY)\"";
    STARTUPINFOW start;
    memset(&start, 0, sizeof(start));
    start.cb = sizeof(start);
    if (!CreateProcessW(NULL, command, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &start, &saying)) memset(&saying, 0, sizeof(saying));
}

// Windows' own threads, so that a packed game needs no extra library
struct OPXPlatformThread { HANDLE handle; void (*work)(void*); void* data; };
struct OPXPlatformLock   { CRITICAL_SECTION section; CONDITION_VARIABLE woken; };

static DWORD WINAPI run_thread(LPVOID p) { OPXPlatformThread* t = p; t->work(t->data); return 0; }
static bool begin_thread(OPXPlatformThread* t) { return (t->handle = CreateThread(NULL, 0, run_thread, t, 0, NULL)) != NULL; }
static void end_thread(OPXPlatformThread* t) { WaitForSingleObject(t->handle, INFINITE); CloseHandle(t->handle); }
int opx_platform_cores(void) { SYSTEM_INFO info; GetSystemInfo(&info); return info.dwNumberOfProcessors > 0 ? (int)info.dwNumberOfProcessors : 1; }
uintptr_t opx_platform_thread_id(void) { return (uintptr_t)GetCurrentThreadId(); }
static bool begin_lock(OPXPlatformLock* l) { InitializeCriticalSection(&l->section); InitializeConditionVariable(&l->woken); return true; }
static void end_lock(OPXPlatformLock* l) { DeleteCriticalSection(&l->section); }
void opx_platform_lock(OPXPlatformLock* l) { EnterCriticalSection(&l->section); }
void opx_platform_unlock(OPXPlatformLock* l) { LeaveCriticalSection(&l->section); }
void opx_platform_wait(OPXPlatformLock* l) { SleepConditionVariableCS(&l->woken, &l->section, INFINITE); }
void opx_platform_wake(OPXPlatformLock* l) { WakeAllConditionVariable(&l->woken); }

double opx_platform_time(void) {
    LARGE_INTEGER now, each;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&each);
    return (double)now.QuadPart / (double)each.QuadPart;
}

uint32_t opx_platform_random(void) {
    unsigned int n = 0;
    return rand_s(&n) == 0 ? n : (uint32_t)GetTickCount64();
}

typedef SOCKET Socket;
typedef int    Length;
#define NO_SOCKET INVALID_SOCKET
static bool net_begin(void) { WSADATA data; return WSAStartup(MAKEWORD(2, 2), &data) == 0; }
static void net_end(void) { WSACleanup(); }
static void close_socket(Socket s) { closesocket(s); }
static bool never_wait(Socket s) { u_long on = 1; return ioctlsocket(s, FIONBIO, &on) == 0; }
static bool nothing_more(void) { return WSAGetLastError() == WSAEWOULDBLOCK; }

#else

#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <mach-o/dyld.h>

static int usb_number(io_service_t device, CFStringRef name) {
    int value = 0;
    CFTypeRef number = IORegistryEntryCreateCFProperty(device, name, kCFAllocatorDefault, 0);
    if (number && CFGetTypeID(number) == CFNumberGetTypeID()) CFNumberGetValue(number, kCFNumberIntType, &value);
    if (number) CFRelease(number);
    return value;
}

bool opx_platform_pad_in_x_mode(void) {
    io_iterator_t devices;
    if (IOServiceGetMatchingServices(MACH_PORT_NULL, IOServiceMatching("IOUSBHostDevice"), &devices) != KERN_SUCCESS) return false;
    bool found = false;
    for (io_service_t d; (d = IOIteratorNext(devices)); IOObjectRelease(d)) {
        int maker = usb_number(d, CFSTR("idVendor")), product = usb_number(d, CFSTR("idProduct"));
        if (maker == 0x046d && product >= 0xc21d && product <= 0xc21f) found = true;   // F310, F510 and F710
    }
    IOObjectRelease(devices);
    return found;
}
#else
bool opx_platform_pad_in_x_mode(void) { return false; }
#endif

bool opx_platform_program(char* out, size_t capacity) {
#ifdef __APPLE__
    char path[PATH_MAX], real[PATH_MAX];
    uint32_t size = sizeof(path);
    if (_NSGetExecutablePath(path, &size) != 0 || !realpath(path, real)) return false;
    return snprintf(out, capacity, "%s", real) < (int)capacity;
#else
    ssize_t n = readlink("/proc/self/exe", out, capacity);
    if (n <= 0 || (size_t)n >= capacity) return false;
    out[n] = '\0';
    return true;
#endif
}

bool opx_platform_data_dir(char* out, size_t capacity) {
    const char* home = getenv("HOME");
#ifdef __APPLE__
    const char* inside = "/Library/Application Support";
#else
    const char* inside = "/.local/share";
    const char* data = getenv("XDG_DATA_HOME");
    if (data && data[0] == '/') { home = data; inside = ""; }
#endif
    if (!home || !*home) return false;
    int n = snprintf(out, capacity, "%s%s", home, inside);
    return n > 0 && (size_t)n < capacity;
}

bool opx_platform_make_dir(const char* path) { return mkdir(path, 0755) == 0 || errno == EEXIST; }

bool opx_platform_replace(const char* from, const char* to) { return rename(from, to) == 0; }

bool opx_platform_flush(FILE* f) { return fflush(f) == 0 && fsync(fileno(f)) == 0; }

uint64_t opx_platform_changed(const char* path) {
    struct stat st;
    if (stat(path, &st) != 0) return 0;
#ifdef __APPLE__
    return (uint64_t)st.st_mtimespec.tv_sec * 1000000000u + (uint64_t)st.st_mtimespec.tv_nsec;
#else
    return (uint64_t)st.st_mtim.tv_sec * 1000000000u + (uint64_t)st.st_mtim.tv_nsec;
#endif
}

void opx_platform_alert(const char* title, const char* text) { (void)title; (void)text; }

extern char** environ;

void opx_platform_say(const char* text) {
    static pid_t saying;
    if (saying > 0) {
        if (waitpid(saying, NULL, WNOHANG) == 0) {
            kill(saying, SIGTERM);
            waitpid(saying, NULL, 0);
        }
        saying = 0;
    }
#ifdef __APPLE__
    char* const command[] = {"say", "--", (char*)text, NULL};
#else
    char* const command[] = {"spd-say", "--wait", "--", (char*)text, NULL};
#endif
    if (posix_spawnp(&saying, command[0], NULL, NULL, command, environ) != 0) saying = 0;
}

struct OPXPlatformThread { pthread_t handle; void (*work)(void*); void* data; };
struct OPXPlatformLock   { pthread_mutex_t mutex; pthread_cond_t woken; };

static void* run_thread(void* p) { OPXPlatformThread* t = p; t->work(t->data); return NULL; }
static bool begin_thread(OPXPlatformThread* t) { return pthread_create(&t->handle, NULL, run_thread, t) == 0; }
static void end_thread(OPXPlatformThread* t) { pthread_join(t->handle, NULL); }
int opx_platform_cores(void) { const long n = sysconf(_SC_NPROCESSORS_ONLN); return n > 0 ? (int)n : 1; }
uintptr_t opx_platform_thread_id(void) { return (uintptr_t)pthread_self(); }
static bool begin_lock(OPXPlatformLock* l) { return pthread_mutex_init(&l->mutex, NULL) == 0 && pthread_cond_init(&l->woken, NULL) == 0; }
static void end_lock(OPXPlatformLock* l) { pthread_cond_destroy(&l->woken); pthread_mutex_destroy(&l->mutex); }
void opx_platform_lock(OPXPlatformLock* l) { pthread_mutex_lock(&l->mutex); }
void opx_platform_unlock(OPXPlatformLock* l) { pthread_mutex_unlock(&l->mutex); }
void opx_platform_wait(OPXPlatformLock* l) { pthread_cond_wait(&l->woken, &l->mutex); }
void opx_platform_wake(OPXPlatformLock* l) { pthread_cond_broadcast(&l->woken); }

double opx_platform_time(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

uint32_t opx_platform_random(void) {
#ifdef __APPLE__
    return arc4random();
#else
    uint32_t n = 0;
    return getentropy(&n, sizeof(n)) == 0 ? n : (uint32_t)time(NULL);
#endif
}

typedef int       Socket;
typedef socklen_t Length;
#define NO_SOCKET (-1)
static bool net_begin(void) { return true; }
static void net_end(void) {}
static void close_socket(Socket s) { close(s); }
static bool never_wait(Socket s) { return fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK) == 0; }
static bool nothing_more(void) { return errno == EAGAIN || errno == EWOULDBLOCK; }

#endif

OPXPlatformThread* opx_platform_thread_start(void (*work)(void* data), void* data) {
    OPXPlatformThread* t = calloc(1, sizeof(*t));
    if (!t) return NULL;
    t->work = work;
    t->data = data;
    if (begin_thread(t)) return t;
    free(t);
    return NULL;
}

void opx_platform_thread_join(OPXPlatformThread* t) {
    if (!t) return;
    end_thread(t);
    free(t);
}

OPXPlatformLock* opx_platform_lock_make(void) {
    OPXPlatformLock* l = calloc(1, sizeof(*l));
    if (l && !begin_lock(l)) { free(l); return NULL; }
    return l;
}

void opx_platform_lock_free(OPXPlatformLock* l) {
    if (!l) return;
    end_lock(l);
    free(l);
}

// ── The network: the same on all of them from here ────────────────────────────

struct OPXPlatformSocket { Socket handle; };

static struct sockaddr_in wire_address(const OPXPlatformAddress* a) {
    struct sockaddr_in in;
    memset(&in, 0, sizeof(in));
    in.sin_family      = AF_INET;
    in.sin_addr.s_addr = a->ip;
    in.sin_port        = a->port;
    return in;
}

OPXPlatformSocket* opx_platform_socket_open(uint16_t port) {
    OPXPlatformSocket* s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    if (!net_begin()) { free(s); return NULL; }
    s->handle = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    const OPXPlatformAddress any = {htonl(INADDR_ANY), htons(port)};
    const struct sockaddr_in in = wire_address(&any);
    if (s->handle != NO_SOCKET && bind(s->handle, (const struct sockaddr*)&in, sizeof(in)) == 0 && never_wait(s->handle)) return s;
    opx_platform_socket_close(s);
    return NULL;
}

void opx_platform_socket_close(OPXPlatformSocket* s) {
    if (!s) return;
    if (s->handle != NO_SOCKET) close_socket(s->handle);
    net_end();
    free(s);
}

uint16_t opx_platform_socket_port(const OPXPlatformSocket* s) {
    struct sockaddr_in in;
    Length length = sizeof(in);
    return getsockname(s->handle, (struct sockaddr*)&in, &length) == 0 ? ntohs(in.sin_port) : 0;
}

bool opx_platform_address(const char* name, uint16_t port, OPXPlatformAddress* out) {
    struct addrinfo want, *found = NULL;
    memset(&want, 0, sizeof(want));
    want.ai_family   = AF_INET;
    want.ai_socktype = SOCK_DGRAM;
    if (!name || getaddrinfo(name, NULL, &want, &found) != 0 || !found) return false;
    struct sockaddr_in in;
    memcpy(&in, found->ai_addr, sizeof(in));
    freeaddrinfo(found);
    *out = (OPXPlatformAddress){in.sin_addr.s_addr, htons(port)};
    return true;
}

bool opx_platform_same_address(const OPXPlatformAddress* a, const OPXPlatformAddress* b) { return a->ip == b->ip && a->port == b->port; }

void opx_platform_socket_send(OPXPlatformSocket* s, const OPXPlatformAddress* to, const void* data, size_t size) {
    const struct sockaddr_in in = wire_address(to);
    (void)!sendto(s->handle, data, (int)size, 0, (const struct sockaddr*)&in, sizeof(in));   // may be lost, like all UDP
}

int opx_platform_socket_receive(OPXPlatformSocket* s, OPXPlatformAddress* from, void* data, size_t capacity) {
    struct sockaddr_in in;
    Length length = sizeof(in);
    const int size = (int)recvfrom(s->handle, data, (int)capacity, 0, (struct sockaddr*)&in, &length);
    if (size < 0) return nothing_more() ? -1 : 0;   // such as: what was sent before found nobody there
    *from = (OPXPlatformAddress){in.sin_addr.s_addr, in.sin_port};
    return size;
}
