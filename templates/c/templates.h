/* Test templates: a rule stated once, checked on many random cases.
 *
 * A template knows only the rule. The test gives it the program's own function
 * and a generator of inputs. Every template returns a tt_result; when `ok` is
 * false, `message` names the template, the seed and what went wrong, and
 * running with that seed as `first_seed` and `seeds` 1 makes the same case
 * again. The timing of threads is the one thing that a seed does not repeat.
 *
 * Values are plain blocks of memory of a fixed size (a number, a struct, a
 * struct with a length and a buffer). The library copies them byte by byte,
 * so the function under test may change its input. Clear a struct before
 * filling it, or give its type a `compare`: bytes between fields count too.
 *
 * C11 and POSIX threads. See README.md for the list and an example.
 */
#ifndef TT_TEMPLATES_H
#define TT_TEMPLATES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TT_WHY 256        /* room for a reason, always ended with a 0 */
#define TT_MAX_STEPS 100  /* longest generated history */

typedef struct {
    bool ok;
    int ran;              /* cases that were not skipped */
    char message[1024];
} tt_result;

/* NULL in place of options means the defaults: seeds from 0, at least 1 case,
 * and 200 seeds. Slow templates take fewer: safe_under_threads 100,
 * finishes_within 20, survives_faults and no_starvation 10, no_leak 5. */
typedef struct {
    uint64_t first_seed;
    int seeds;
    int min_cases;
} tt_options;

typedef struct {
    int64_t low, high;    /* both included; both 0 means every number */
} tt_range;

typedef struct {
    uint64_t state;
    tt_range keys, values;             /* of the textbook, if there is one */
    int64_t known[TT_MAX_STEPS * 4];   /* keys drawn before, see tt_key */
    int known_count;
} tt_random;

uint64_t tt_next(tt_random *rng);
int64_t tt_between(tt_random *rng, int64_t low, int64_t high);   /* both included */
int64_t tt_key(tt_random *rng);                                  /* any number, half the time one drawn before */
int64_t tt_edgy(tt_random *rng, tt_range range);                 /* often a small one or an extreme, such as 0 */

typedef struct {
    size_t size;
    int (*compare)(const void *a, const void *b);        /* 0 when equal, like qsort; NULL: the bytes */
    void (*show)(const void *value, char *text, size_t room);   /* for messages; NULL: hex */
    void (*drop)(void *value);                           /* frees what a generated value points to; may be NULL */
} tt_type;   /* pairs, triples and lists are shown as bytes and not dropped: use values without pointers there */

/* In tt_double, not-a-number equals itself and is in order with no number. */
extern const tt_type tt_int64, tt_double;

/* Writes a case to `out`; false skips this seed. */
typedef bool (*tt_generate)(tt_random *rng, void *out);
/* Reads `in`, which is a copy, and writes `out`, which starts as zeros. */
typedef void (*tt_function)(void *in, void *out);
/* Whether a rule holds; may write a reason of up to TT_WHY characters. */
typedef bool (*tt_check)(const void *a, const void *b, char *why);
/* Writes up to `room` items and returns how many; negative skips this seed. */
typedef int (*tt_generate_list)(tt_random *rng, void *items, int room);

/* ---- is the result right? ------------------------------------------------ */

/* Any rule about one case. `check` gets the case twice, so that it is a tt_check. */
tt_result tt_for_all(tt_type in, tt_generate cases, tt_check check, const tt_options *options);
/* holds(x, f(x)) */
tt_result tt_postcondition(tt_type in, tt_type out, tt_function f, tt_generate cases, tt_check holds,
                           const tt_options *options);
/* f(x) == reference(x). f as its own reference: the same input gives the same result. */
tt_result tt_matches_reference(tt_type in, tt_type out, tt_function f, tt_function reference, tt_generate cases,
                               const tt_options *options);
/* expect(f(x), f(changed x)); `change` works in place */
tt_result tt_metamorphic(tt_type in, tt_type out, tt_function f, tt_generate cases, void (*change)(void *x),
                         tt_check expect, const tt_options *options);
/* low(x) <= f(x) <= high(x); one of the two may be NULL. `out` needs a compare. */
tt_result tt_bounded(tt_type in, tt_type out, tt_function f, tt_generate cases, tt_function low, tt_function high,
                     const tt_options *options);
/* `pairs` writes a and b, one after the other, with a <= b: f(a) <= f(b). `out` needs a compare. */
tt_result tt_monotonic(tt_type in, tt_type out, tt_function f, tt_generate pairs, const tt_options *options);
/* f writes up to `room` items and returns how many: the input items, each as often, in any order. */
tt_result tt_nothing_lost(tt_type item, int room, tt_generate_list cases,
                          int (*f)(void *items, int count, void *out, int room), const tt_options *options);
/* A walk that stops and resumes: `reached`, over all its parts, reads `order` round and round. */
tt_result tt_in_order(tt_type item, int room,
                      bool (*walk)(tt_random *rng, void *reached, int *reached_count, void *order, int *order_count,
                                   int room),
                      const tt_options *options);

/* ---- does it stay consistent? -------------------------------------------- */

/* f(f(x)) == f(x) */
tt_result tt_idempotent(tt_type type, tt_function f, tt_generate cases, const tt_options *options);
/* A second act(system) changes nothing that `observe` sees. */
tt_result tt_idempotent_in_place(tt_type system, tt_type seen, tt_generate systems, void (*act)(void *system),
                                 tt_function observe, const tt_options *options);
/* f(shuffled items) == f(items) */
tt_result tt_order_independent(tt_type item, tt_type out, int room, tt_generate_list cases,
                               void (*f)(void *items, int count, void *out), const tt_options *options);
/* decode(encode(x)) == x */
tt_result tt_round_trip(tt_type plain, tt_type coded, tt_function encode, tt_function decode, tt_generate cases,
                        const tt_options *options);
/* undo(state, receipt) puts back what do_(state, argument, receipt) changed, as `observe` sees it. */
tt_result tt_undoes(tt_type state, tt_type argument, tt_type receipt, tt_type seen, tt_generate states,
                    tt_generate arguments, void (*do_)(void *state, void *argument, void *receipt),
                    void (*undo)(void *state, void *receipt), tt_function observe, const tt_options *options);
/* `triples` writes a, b and c: a ~ a; a ~ b as b ~ a; with `chains`, a ~ b ~ c gives a ~ c. */
tt_result tt_equivalence_relation(tt_type type, bool (*same)(const void *a, const void *b), tt_generate triples,
                                  bool chains, const tt_options *options);

/* ---- does it work through many steps? ------------------------------------ */

/* The thing under test, or the simple model of it. */
typedef struct {
    void *(*make)(void);
    void (*drop)(void *thing);
    void *(*copy)(const void *thing);     /* only a model for tt_linearizable needs it */
    void *(*reopen)(void *thing);         /* saves and frees it, returns one read back; may be NULL */
} tt_thing;

typedef void (*tt_call)(void *thing, void *argument, void *result, const void *context);

typedef struct {
    const char *name;
    tt_type argument;                     /* size 0: none */
    tt_generate generate;                 /* NULL when there is none */
    tt_type result;                       /* size 0: not compared */
    tt_call real, model;
    const void *context;                  /* handed to both */
} tt_step;

/* Random steps on both: every result is equal, and agree(real, model) holds after each. `agree` may be NULL. */
tt_result tt_stateful(tt_thing real, tt_thing model, const tt_step *steps, int step_count, tt_check agree,
                      const tt_options *options);

/* A textbook type: a model with its steps. Keys and values are numbers; the
 * test turns a number into its own key, for example with snprintf. */
typedef struct {
    const char *name;
    tt_thing model;
    tt_step steps[4];
    int step_count;
    tt_range keys, values;                /* narrow these for a thing that does not take every number.
                                           * A counter starts with values from 1 to 2^40, so that no total overflows. */
} tt_textbook;

typedef struct {
    void (*add)(void *set, int64_t item);
    void (*remove)(void *set, int64_t item);
    bool (*contains)(void *set, int64_t item);
    int64_t (*size)(void *set);                             /* may be NULL; finds items kept twice */
} tt_set_calls;

typedef struct {
    void (*put)(void *map, int64_t key, int64_t value);
    bool (*get)(void *map, int64_t key, int64_t *value);    /* false: no such key */
    void (*remove)(void *map, int64_t key);                 /* may be NULL */
    int64_t (*size)(void *map);                             /* may be NULL */
} tt_map_calls;

typedef enum { TT_FIRST_IN_FIRST_OUT, TT_LAST_IN_FIRST_OUT, TT_SMALLEST_FIRST } tt_queue_order;

typedef struct {
    void (*push)(void *queue, int64_t item);
    bool (*pop)(void *queue, int64_t *item);                /* false: empty */
    int64_t (*size)(void *queue);                           /* may be NULL */
    tt_queue_order order;
} tt_queue_calls;

typedef struct {
    void (*add)(void *counter, int64_t key, int64_t amount);
    int64_t (*get)(void *counter, int64_t key);             /* 0 for a key never added */
    void (*reset)(void *counter, int64_t key);              /* may be NULL */
} tt_counter_calls;

/* The calls must outlive the textbook. */
tt_textbook tt_a_set(const tt_set_calls *calls);
tt_textbook tt_a_map(const tt_map_calls *calls);
tt_textbook tt_a_queue(const tt_queue_calls *calls);
tt_textbook tt_a_counter(const tt_counter_calls *calls);

/* The real thing answers as the textbook type does. */
tt_result tt_behaves_like(tt_thing real, tt_textbook textbook, const tt_options *options);

/* ---- what if something goes wrong? --------------------------------------- */

/* f(x) returns: no bad memory access, division by zero, abort or failed assert.
 * Endless recursion ends the whole test program instead. */
tt_result tt_never_crashes(tt_type in, void (*f)(void *x), tt_generate cases, const tt_options *options);

/* `pairs` writes an old and a new value. save(folder, new) over the old one is
 * killed, meets a full disk or meets a file held open, at every step it takes.
 * Then load(folder) must read the old or the new, a save that returned true did
 * save the new, and saving once more must work. From the kill on, every file
 * call fails and changes nothing; save then returns by itself, so it must not
 * retry forever. It opens and closes its files itself.
 * Compile the code under test with `-include hooks.h`, or no step is seen.
 * `silent` is for a save that may fail without returning false. */
tt_result tt_survives_faults(tt_type value, bool (*save)(const char *folder, const void *value),
                             bool (*load)(const char *folder, void *value), tt_generate pairs, bool silent,
                             const tt_options *options);

/* run() does work(item) for the items 0 to count-1, some of which fail. It sets
 * done[item] and results[item] for exactly those that did not. */
tt_result tt_spares_the_rest(void (*run)(bool (*work)(int item, int64_t *result), int count, bool *done,
                                         int64_t *results),
                             const tt_options *options);

/* ---- does it waste anything? --------------------------------------------- */

/* held() is the same after use(x) as before it. */
tt_result tt_resources_returned(tt_type in, void (*use)(void *x), int64_t (*held)(void), tt_generate cases,
                                const tt_options *options);

/* Used again and again, it does not keep more than `allow` bytes per call.
 * Compile the code under test with `-include hooks.h`, or no memory is seen. */
tt_result tt_no_leak(tt_type in, void (*use)(void *x), tt_generate cases, double allow, const tt_options *options);

/* use(x) makes the same call at most `times` times. The test's stand-in for the
 * expensive call reports each one with tt_called(argument, size). */
tt_result tt_calls_at_most(tt_type in, void (*use)(void *x), tt_generate cases, int times, const tt_options *options);
void tt_called(const void *argument, size_t size);

/* ---- many threads at once ------------------------------------------------- */

/* Code compiled with `-fsanitize-coverage=trace-pc` pauses at random places
 * while these run, which makes threads meet far more often. tt_pause() does the
 * same at a place of your choice. A pass means that no race was found. */
void tt_pause(void);

/* `threads` threads share one thing and act on the items 0 to items-1. All
 * finish, and holds(thing, &items) is true at the end. With at_most > 0, act
 * wraps the limited part in tt_enter and tt_leave. */
tt_result tt_safe_under_threads(tt_thing thing, void (*act)(void *thing, int item), int items, int threads,
                                tt_check holds, int at_most, double seconds, const tt_options *options);
void tt_enter(void);
void tt_leave(void);

/* Threads make the steps of the textbook at once; some one-at-a-time order of them gives the same results. */
tt_result tt_linearizable(tt_thing real, tt_textbook textbook, double seconds, const tt_options *options);

/* submit(thing, waiting, task, argument) queues task(argument) and returns at
 * once. The one waiting task runs before `patience` rivals have, while `backlog`
 * rivals are always queued. Take a backlog well above the number of workers.
 * drop() must stop the workers. */
tt_result tt_no_starvation(tt_thing thing,
                           void (*submit)(void *thing, bool waiting, void (*task)(void *argument), void *argument),
                           int patience, int backlog, double seconds, const tt_options *options);

/* f(x) returns within `seconds`. A call that does not is left behind on its thread. */
tt_result tt_finishes_within(tt_type in, void (*f)(void *x), tt_generate cases, double seconds,
                             const tt_options *options);

#ifdef __cplusplus
}
#endif
#endif
