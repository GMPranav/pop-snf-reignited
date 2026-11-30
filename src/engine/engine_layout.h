#ifndef ENGINE_LAYOUT_H
#define ENGINE_LAYOUT_H
/*
 * Offsets into the supported libS3DClient.so (see engine_version.h), relative to the address it is loaded at.
 * They were reverse-engineered from that exact binary, which is why its hash is checked before anything is patched.
 * Binary patches are listed with the code that applies them (host/engine_patches.cpp, mods/soft_mods.cpp).
 */

/* Static pointer to the ClientEngine singleton (also read by PoPSnF_LiveSplit.asl) */
#define ENGINE_RVA_CLIENT_ENGINE_PTR   0x00A39728u
/* Kernel structure used for renderer / HUD diagnostics */
#define ENGINE_RVA_KERNEL              0x00A3DC0Cu
/* Graphics driver id (3 = GLES2) and current context */
#define ENGINE_RVA_GFX_DRIVER          0x00BC0930u
#define ENGINE_RVA_GFX_CONTEXT         0x00BC0934u
/* Return address inside the engine's allocation wrapper; used to attribute allocations to its caller */
#define ENGINE_RVA_ALLOC_WRAPPER_RET   0x004EB594u

/* Unexported comparators passed to qsort(), re-implemented natively (bridge/libc_comparators.c) */
#define ENGINE_RVA_CMP_HUD_ZORDER      0x00610BA8u
#define ENGINE_RVA_CMP_66A45C          0x0066A45Cu
#define ENGINE_RVA_CMP_65F200          0x0065F200u
#define ENGINE_RVA_CMP_5E8A1C          0x005E8A1Cu
#define ENGINE_RVA_CMP_797D38          0x00797D38u
#define ENGINE_RVA_CMP_643228          0x00643228u
#define ENGINE_RVA_CMP_6432B0          0x006432B0u
#define ENGINE_RVA_CMP_643324          0x00643324u
#define ENGINE_RVA_CMP_643398          0x00643398u
#define ENGINE_RVA_CMP_6433F8          0x006433F8u
#define ENGINE_RVA_CMP_643438          0x00643438u

#endif /* ENGINE_LAYOUT_H */
