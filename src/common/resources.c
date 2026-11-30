#include "resources.h"

#include <windows.h>

const unsigned char *resource_load(int id, size_t *size) {
    if (size) *size = 0;
    HRSRC info = FindResourceA(NULL, MAKEINTRESOURCEA(id), MAKEINTRESOURCEA(10) /* RT_RCDATA */);
    if (!info) return NULL;
    HGLOBAL handle = LoadResource(NULL, info);
    if (!handle) return NULL;
    const unsigned char *data = (const unsigned char *)LockResource(handle);
    if (data && size) *size = SizeofResource(NULL, info);
    return data;
}
