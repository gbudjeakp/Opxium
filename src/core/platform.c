#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#else
#define _DEFAULT_SOURCE
#endif
#include "platform.h"
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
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

#else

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

#endif
