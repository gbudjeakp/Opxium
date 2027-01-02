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
// How many things the processor can do at once, at least 1
int opx_platform_cores(void);
// Tells the player something when there is no terminal to read it in. Only does something on Windows
void opx_platform_alert(const char* title, const char* text);

// Says it aloud, instead of what it was saying. Comes back at once
void opx_platform_say(const char* text);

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

// ── The network ───────────────────────────────────────────────────────────────

double   opx_platform_time(void);      // seconds since some moment; never goes back
uint32_t opx_platform_random(void);    // that nobody can guess

// UDP, over IPv4
typedef struct { uint32_t ip; uint16_t port; } OPXPlatformAddress;   // as they go over the wire
typedef struct OPXPlatformSocket OPXPlatformSocket;
OPXPlatformSocket* opx_platform_socket_open(uint16_t port);          // 0 takes a free one; NULL if it cannot
void     opx_platform_socket_close(OPXPlatformSocket* s);
uint16_t opx_platform_socket_port(const OPXPlatformSocket* s);
bool     opx_platform_address(const char* name, uint16_t port, OPXPlatformAddress* out);   // while a socket is open
bool     opx_platform_same_address(const OPXPlatformAddress* a, const OPXPlatformAddress* b);
void     opx_platform_socket_send(OPXPlatformSocket* s, const OPXPlatformAddress* to, const void* data, size_t size);
// How many bytes came, never waiting: -1 when there is nothing more, 0 for something to pass over
int      opx_platform_socket_receive(OPXPlatformSocket* s, OPXPlatformAddress* from, void* data, size_t capacity);

#endif // OPXIUM_PLATFORM_H
