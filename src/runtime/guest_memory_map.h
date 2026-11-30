#ifndef GUEST_MEMORY_MAP_H
#define GUEST_MEMORY_MAP_H
/*
 * The one place that assigns fixed addresses in the 32-bit guest address space.
 *
 * Anything that needs a fixed guest buffer gets a region here, in ascending address order, and a line in the
 * overlap check at the bottom of this file. Do not write a literal guest address anywhere else.
 *
 * Addresses that belong to the engine binary itself (offsets into libS3DClient.so) are in engine/engine_layout.h.
 */

#include <stdint.h>

#define GUEST_MEMORY_SIZE            (512u * 1024u * 1024u)

/* Return address given to guest calls made by the host: holds the "halt" SVC instructions */
#define GUEST_HALT_SENTINEL_ADDR     0x00000800u
#define GUEST_HALT_SENTINEL_SIZE     0x00000010u

/* Fake Android JavaVM and JNIEnv function tables */
#define FAKE_VM_ADDR                 0x00004000u
#define FAKE_ENV_ADDR                0x00005000u
#define FAKE_JNI_TABLE_SIZE          0x00001000u

/* Start-up strings handed to the engine */
#define STR_VER_ADDR                 0x00006000u
#define STR_DIR_ADDR                 0x00006100u
#define STR_LANG_ADDR                0x00006200u
#define CSTR_LANG_ADDR               0x00006300u
#define STR_SLOT_SIZE                0x00000100u

/* Arguments of S3DClient_SendEventToCurrentUser */
#define GUEST_AI_NAME_ADDR           0x00007000u
#define GUEST_AI_EVENT_ADDR          0x00007100u
#define GUEST_AI_STR_SIZE            0x00000100u

/* Touch event array passed to engineOnTouchesChange */
#define GUEST_TOUCH_BUFFER_ADDR      0x00007200u
#define GUEST_TOUCH_BUFFER_SIZE      0x00000100u

/* Static result buffers of the libc wrappers (localtime, strerror, readdir, __errno) */
#define GUEST_LOCALTIME_ADDR         0x00008000u
#define GUEST_LOCALTIME_SIZE         0x00000100u
#define GUEST_STRERROR_ADDR          0x00008100u
#define GUEST_STRERROR_SIZE          0x00000100u
#define GUEST_DIRENT_ADDR            0x00008200u
#define GUEST_DIRENT_SIZE            0x00000200u
#define GUEST_ERRNO_ADDR             0x00008400u
#define GUEST_ERRNO_SIZE             0x00000010u

/* Strings returned by glGetString */
#define GUEST_GL_VENDOR_ADDR         0x00009000u
#define GUEST_GL_RENDERER_ADDR       0x00009200u
#define GUEST_GL_VERSION_ADDR        0x00009400u
#define GUEST_GL_STRING_SIZE         0x00000200u
#define GUEST_GL_EXTENSIONS_ADDR     0x00009600u
#define GUEST_GL_EXTENSIONS_SIZE     0x00002000u

/* SVC trampolines for imported functions */
#define GUEST_TRAMPOLINE_BASE        0x00010000u
#define GUEST_TRAMPOLINE_MAX         2048u
#define GUEST_TRAMPOLINE_STRIDE      8u

/* Storage for imported data objects (__stack_chk_guard, _ctype_, __sF, ...) */
#define GUEST_DATA_IMPORT_BASE       0x00030000u
#define GUEST_DATA_IMPORT_MAX        64u
#define GUEST_DATA_IMPORT_STRIDE     1024u

/* ARM helper routines injected by the Clean Shop soft-mod, and their hit counters.
 * The addresses are also encoded in the routines' machine code (mods/soft_mods.cpp). */
#define GUEST_CAVE_STRIP_COINS_ADDR  0x00040000u
#define GUEST_CAVE_STRIP_COUNT_ADDR  0x00040100u
#define GUEST_CAVE_FILTER_COINS_ADDR 0x00040200u
#define GUEST_CAVE_FILTER_COUNT_ADDR 0x00040300u
#define GUEST_CAVE_SIZE              0x00000100u

/* libS3DClient.so is loaded here and must end below the JNI string ring */
#define GUEST_MODULE_BASE            0x01000000u

/* Ring buffer for the transient strings returned through JNI */
#define GUEST_JNI_STRINGS_ADDR       0x01FF0000u
#define GUEST_JNI_STRINGS_END        0x01FFF000u

/* Guest heap: from here up to the stack reserve at the top of the address space */
#define GUEST_HEAP_BASE              0x02000000u
#define GUEST_STACK_RESERVE          (32u * 1024u * 1024u)

/* ---- compile-time overlap check: each region must end at or before the start of the next ---- */
#ifdef __cplusplus
#define GUEST_ORDERED(end, next) static_assert((end) <= (next), "guest memory regions overlap: " #end " > " #next)
#else
#define GUEST_ORDERED(end, next) _Static_assert((end) <= (next), "guest memory regions overlap: " #end " > " #next)
#endif

GUEST_ORDERED(GUEST_HALT_SENTINEL_ADDR + GUEST_HALT_SENTINEL_SIZE, FAKE_VM_ADDR);
GUEST_ORDERED(FAKE_VM_ADDR + FAKE_JNI_TABLE_SIZE, FAKE_ENV_ADDR);
GUEST_ORDERED(FAKE_ENV_ADDR + FAKE_JNI_TABLE_SIZE, STR_VER_ADDR);
GUEST_ORDERED(STR_VER_ADDR + STR_SLOT_SIZE, STR_DIR_ADDR);
GUEST_ORDERED(STR_DIR_ADDR + STR_SLOT_SIZE, STR_LANG_ADDR);
GUEST_ORDERED(STR_LANG_ADDR + STR_SLOT_SIZE, CSTR_LANG_ADDR);
GUEST_ORDERED(CSTR_LANG_ADDR + STR_SLOT_SIZE, GUEST_AI_NAME_ADDR);
GUEST_ORDERED(GUEST_AI_NAME_ADDR + GUEST_AI_STR_SIZE, GUEST_AI_EVENT_ADDR);
GUEST_ORDERED(GUEST_AI_EVENT_ADDR + GUEST_AI_STR_SIZE, GUEST_TOUCH_BUFFER_ADDR);
GUEST_ORDERED(GUEST_TOUCH_BUFFER_ADDR + GUEST_TOUCH_BUFFER_SIZE, GUEST_LOCALTIME_ADDR);
GUEST_ORDERED(GUEST_LOCALTIME_ADDR + GUEST_LOCALTIME_SIZE, GUEST_STRERROR_ADDR);
GUEST_ORDERED(GUEST_STRERROR_ADDR + GUEST_STRERROR_SIZE, GUEST_DIRENT_ADDR);
GUEST_ORDERED(GUEST_DIRENT_ADDR + GUEST_DIRENT_SIZE, GUEST_ERRNO_ADDR);
GUEST_ORDERED(GUEST_ERRNO_ADDR + GUEST_ERRNO_SIZE, GUEST_GL_VENDOR_ADDR);
GUEST_ORDERED(GUEST_GL_VENDOR_ADDR + GUEST_GL_STRING_SIZE, GUEST_GL_RENDERER_ADDR);
GUEST_ORDERED(GUEST_GL_RENDERER_ADDR + GUEST_GL_STRING_SIZE, GUEST_GL_VERSION_ADDR);
GUEST_ORDERED(GUEST_GL_VERSION_ADDR + GUEST_GL_STRING_SIZE, GUEST_GL_EXTENSIONS_ADDR);
GUEST_ORDERED(GUEST_GL_EXTENSIONS_ADDR + GUEST_GL_EXTENSIONS_SIZE, GUEST_TRAMPOLINE_BASE);
GUEST_ORDERED(GUEST_TRAMPOLINE_BASE + GUEST_TRAMPOLINE_MAX * GUEST_TRAMPOLINE_STRIDE, GUEST_DATA_IMPORT_BASE);
GUEST_ORDERED(GUEST_DATA_IMPORT_BASE + GUEST_DATA_IMPORT_MAX * GUEST_DATA_IMPORT_STRIDE, GUEST_CAVE_STRIP_COINS_ADDR);
GUEST_ORDERED(GUEST_CAVE_STRIP_COINS_ADDR + GUEST_CAVE_SIZE, GUEST_CAVE_STRIP_COUNT_ADDR);
GUEST_ORDERED(GUEST_CAVE_STRIP_COUNT_ADDR + GUEST_CAVE_SIZE, GUEST_CAVE_FILTER_COINS_ADDR);
GUEST_ORDERED(GUEST_CAVE_FILTER_COINS_ADDR + GUEST_CAVE_SIZE, GUEST_CAVE_FILTER_COUNT_ADDR);
GUEST_ORDERED(GUEST_CAVE_FILTER_COUNT_ADDR + GUEST_CAVE_SIZE, GUEST_MODULE_BASE);
GUEST_ORDERED(GUEST_MODULE_BASE, GUEST_JNI_STRINGS_ADDR);
GUEST_ORDERED(GUEST_JNI_STRINGS_END, GUEST_HEAP_BASE);
GUEST_ORDERED(GUEST_HEAP_BASE + GUEST_STACK_RESERVE, GUEST_MEMORY_SIZE);

#endif /* GUEST_MEMORY_MAP_H */
