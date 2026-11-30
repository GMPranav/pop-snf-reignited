#include "gles_procs.h"

#define GLES_DEFINE_PROC(ret, name, args) PFN_##name pfn_##name = NULL;
GLES_PROC_LIST(GLES_DEFINE_PROC)
#undef GLES_DEFINE_PROC

void gles_load_procs(void) {
#define GLES_LOAD_PROC(ret, name, args) pfn_##name = (PFN_##name)SDL_GL_GetProcAddress(#name);
    GLES_PROC_LIST(GLES_LOAD_PROC)
#undef GLES_LOAD_PROC
}
