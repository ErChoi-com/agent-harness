/* Shows the library what the code under test does with files and memory.
 *
 *     gcc -include hooks.h -c code_under_test.c
 *
 * The code itself needs no change, except that it cannot define _GNU_SOURCE and
 * the like itself; pass -D_GNU_SOURCE. File calls change only while
 * survives_faults runs. Memory is counted all the time.
 * Not seen: open and write, fputwc and the like, asprintf, aligned_alloc and
 * its relatives, and what a library compiled without this header does.
 */
#ifndef TT_HOOKS_H
#define TT_HOOKS_H
#ifndef __cplusplus

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

FILE *tt_fopen(const char *path, const char *mode);
size_t tt_fwrite(const void *data, size_t size, size_t count, FILE *file);
int tt_fputs(const char *text, FILE *file);
int tt_fputc(int c, FILE *file);
int tt_fprintf(FILE *file, const char *format, ...);
int tt_vfprintf(FILE *file, const char *format, va_list values);
int tt_fflush(FILE *file);
int tt_fclose(FILE *file);
int tt_ferror(FILE *file);
void tt_clearerr(FILE *file);
int tt_rename(const char *from, const char *to);
int tt_remove(const char *path);
void *tt_malloc(size_t size);
void *tt_calloc(size_t count, size_t size);
void *tt_realloc(void *memory, size_t size);
char *tt_strdup(const char *text);
void tt_free(void *memory);

#ifndef TT_NO_MACROS
#undef putc
#undef ferror
#undef clearerr
#define fopen tt_fopen
#define fwrite tt_fwrite
#define fputs tt_fputs
#define fputc tt_fputc
#define putc tt_fputc
#define fprintf tt_fprintf
#define vfprintf tt_vfprintf
#define fflush tt_fflush
#define fclose tt_fclose
#define ferror tt_ferror
#define clearerr tt_clearerr
#define rename tt_rename
#define remove tt_remove
#define unlink tt_remove
#define malloc tt_malloc
#define calloc tt_calloc
#define realloc tt_realloc
#define strdup tt_strdup
#define free tt_free
#endif

#endif
#endif
