/* Shared by the library's own files. Tests include templates.h. */
#ifndef TT_INTERNAL_H
#define TT_INTERNAL_H

#include "templates.h"

/* One case of a template: `value` is the generated case, `context` the template's own arguments. */
typedef bool (*tt_run_case)(void *value, void *context, uint64_t seed, char *why);
typedef bool (*tt_make_case)(tt_random *rng, void *out, void *context);

/* Generates cases and runs them. Everything goes through here, so seeds and messages are the same everywhere. */
tt_result tt_run(const char *name, tt_type type, tt_make_case make, tt_run_case run, void *context,
                 const tt_options *options);

tt_random tt_seeded(uint64_t seed);
bool tt_make_seed(tt_random *rng, void *out, void *context);   /* a case that is only an int64 seed, for a longer run */
int64_t tt_key_known(tt_random *rng, int percent);   /* tt_key with another chance of a key drawn before */
void tt_stop(const char *reason);                 /* ends the program: the library itself cannot go on */
void *tt_new(size_t size);                        /* zeros; ends the program when there is no memory */
void *tt_twin(const void *value, size_t size);    /* a copy */
bool tt_equal(tt_type type, const void *a, const void *b);
const char *tt_show(tt_type type, const void *value, char *text, size_t room);
bool tt_fail(char *why, const char *format, ...); /* writes the reason, returns false */
tt_result tt_refuse(const char *name, const char *reason);

#endif
