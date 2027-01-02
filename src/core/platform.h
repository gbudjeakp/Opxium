#ifndef OPXIUM_PLATFORM_H
#define OPXIUM_PLATFORM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

// What macOS, Linux and Windows do differently with files. Paths use '/' on all of them.

// The full path of this program
bool opx_platform_program(char* out, size_t capacity);
// The folder where this player's programs keep their files
bool opx_platform_data_dir(char* out, size_t capacity);
// True if the folder is there afterwards; errno says why not
bool opx_platform_make_dir(const char* path);
// Renames, also when `to` exists
bool opx_platform_replace(const char* from, const char* to);
// Makes sure that what was written is on the disk
bool opx_platform_flush(FILE* f);
// When the file or folder was changed, in the finest steps the system has; 0 if it is not there
uint64_t opx_platform_changed(const char* path);
// True if a Logitech gamepad is plugged in whose switch is at X. macOS has no driver for that mode, so
// no program gets to see the gamepad. Always false on Linux and Windows, which have one
bool opx_platform_pad_in_x_mode(void);
// Tells the player something when there is no terminal to read it in. Only does something on Windows
void opx_platform_alert(const char* title, const char* text);

// ── A second thread ───────────────────────────────────────────────────────────

typedef struct OPXPlatformThread OPXPlatformThread;
typedef struct OPXPlatformLock   OPXPlatformLock;    // a lock, and something to wait for while holding it

OPXPlatformThread* opx_platform_thread_start(void (*work)(void* data), void* data);   // NULL if it cannot
uintptr_t opx_platform_thread_id(void);                     // of the one that asks
void opx_platform_thread_join(OPXPlatformThread* thread);   // waits until it is done, and frees it
OPXPlatformLock* opx_platform_lock_make(void);
void opx_platform_lock_free(OPXPlatformLock* lock);
void opx_platform_lock(OPXPlatformLock* lock);
void opx_platform_unlock(OPXPlatformLock* lock);
void opx_platform_wait(OPXPlatformLock* lock);   // lets go of the lock until a wake, and has it again after
void opx_platform_wake(OPXPlatformLock* lock);   // everyone who waits

#endif // OPXIUM_PLATFORM_H
