#ifndef COMMON_RESOURCES_H
#define COMMON_RESOURCES_H
/* Binary files from assets/ embedded as RCDATA by the .rc scripts in src/res/. */

#include "../res/resource_ids.h"
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Pointer to an embedded resource (valid for the life of the process) and its size; NULL if it is not there. */
const unsigned char *resource_load(int id, size_t *size);

#ifdef __cplusplus
}
#endif

#endif /* COMMON_RESOURCES_H */
