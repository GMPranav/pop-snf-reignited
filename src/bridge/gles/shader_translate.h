#ifndef SHADER_TRANSLATE_H
#define SHADER_TRANSLATE_H

#ifdef __cplusplus
extern "C" {
#endif

/* Turns a GLSL ES 1.00 shader into GLSL 1.20: adds the version header, defines the precision qualifiers away and
 * comments out "precision" statements. len <= 0 means NUL terminated. Returns a malloc()ed string or NULL. */
char *translate_gles_shader(const char *src, int len);

#ifdef __cplusplus
}
#endif

#endif /* SHADER_TRANSLATE_H */
