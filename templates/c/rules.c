/* The templates about one call, and the engine that all templates share. */
#include "internal.h"

#include <inttypes.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- engine --------------------------------------------------------------- */

uint64_t tt_next(tt_random *rng) {   /* splitmix64 */
    uint64_t z = (rng->state += 0x9E3779B97F4A7C15u);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9u;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBu;
    return z ^ (z >> 31);
}

int64_t tt_between(tt_random *rng, int64_t low, int64_t high) {
    uint64_t span = (uint64_t)high - (uint64_t)low + 1;   /* 0 means every number */
    return (int64_t)((uint64_t)low + (span ? tt_next(rng) % span : tt_next(rng)));
}

int64_t tt_key(tt_random *rng) {
    return tt_key_known(rng, 50);
}
int64_t tt_key_known(tt_random *rng, int percent) {
    int room = (int)(sizeof rng->known / sizeof *rng->known);
    if (rng->known_count && (rng->known_count == room || tt_between(rng, 0, 99) < percent))
        return rng->known[tt_between(rng, 0, rng->known_count - 1)];
    return rng->known[rng->known_count++] = tt_edgy(rng, rng->keys);
}
int64_t tt_edgy(tt_random *rng, tt_range range) {
    static const int64_t edges[] = {0, 1, -1, INT32_MAX, INT32_MIN, INT64_MAX, INT64_MIN};
    if (!range.low && !range.high) range = (tt_range){INT64_MIN, INT64_MAX};
    int64_t kind = tt_between(rng, 0, 3), number = tt_between(rng, -100, 100);
    if (kind == 0) number = edges[tt_between(rng, 0, (int64_t)(sizeof edges / sizeof *edges) - 1)];
    if (kind == 1 || number < range.low || number > range.high) number = tt_between(rng, range.low, range.high);
    return number;
}
bool tt_make_seed(tt_random *rng, void *out, void *context) {
    (void)context;
    *(int64_t *)out = (int64_t)(tt_next(rng) >> 2);
    return true;
}

tt_random tt_seeded(uint64_t seed) {
    tt_random rng;
    memset(&rng, 0, sizeof rng);
    rng.state = seed;
    tt_next(&rng);
    return rng;
}

void tt_stop(const char *reason) {
    fflush(NULL);   /* _Exit does not */
    fprintf(stderr, "test templates: %s\n", reason);
    _Exit(70);
}
void *tt_new(size_t size) {
    void *memory = calloc(1, size ? size : 1);
    if (!memory) tt_stop("out of memory");
    return memory;
}

void *tt_twin(const void *value, size_t size) {
    return memcpy(tt_new(size), value, size);
}

bool tt_equal(tt_type type, const void *a, const void *b) {
    return type.compare ? type.compare(a, b) == 0 : memcmp(a, b, type.size) == 0;
}

const char *tt_show(tt_type type, const void *value, char *text, size_t room) {
    text[0] = 0;
    if (type.show) {
        type.show(value, text, room);
        text[room - 1] = 0;
        return text;
    }
    size_t used = 0;
    for (size_t i = 0; i < type.size && used + 6 < room; i++)
        used += (size_t)snprintf(text + used, room - used, "%02x", ((const unsigned char *)value)[i]);
    if (used / 2 < type.size) snprintf(text + used, room - used, "...");
    return text;
}

bool tt_fail(char *why, const char *format, ...) {
    va_list values;
    va_start(values, format);
    vsnprintf(why, TT_WHY, format, values);
    va_end(values);
    return false;
}

tt_result tt_refuse(const char *name, const char *reason) {
    tt_result result = {false, 0, ""};
    snprintf(result.message, sizeof result.message, "%s: %s", name, reason);
    return result;
}

/* Code under test that calls exit(0) must not look like a pass. */
static const char *running;
static uint64_t running_seed;
static void on_exit_while_running(void) {
    if (!running) return;
    fflush(NULL);   /* _Exit does not */
    fprintf(stderr, "%s broken at seed %" PRIu64 ": the code under test ended the program\n", running, running_seed);
    _Exit(1);
}

tt_result tt_run(const char *name, tt_type type, tt_make_case make, tt_run_case run, void *context,
                 const tt_options *options) {
    tt_options chosen = options ? *options : (tt_options){0, 0, 0};
    if (chosen.seeds <= 0) chosen.seeds = 200;
    if (chosen.min_cases <= 0) chosen.min_cases = 1;
    tt_result result = {true, 0, ""};
    static bool watching;
    if (!watching) watching = atexit(on_exit_while_running) == 0;
    running = name;
    for (int i = 0; result.ok && i < chosen.seeds; i++) {
        uint64_t seed = running_seed = chosen.first_seed + (uint64_t)i;
        tt_random rng = tt_seeded(seed);
        void *value = tt_new(type.size);
        if (make(&rng, value, context)) {
            char why[TT_WHY] = "", shown[TT_WHY];
            tt_show(type, value, shown, sizeof shown);   /* before the run, which may change it */
            result.ran++;
            result.ok = run(value, context, seed, why);
            if (!result.ok)
                snprintf(result.message, sizeof result.message, "%s broken at seed %" PRIu64 ": %s\n  case: %s", name,
                         seed, why[0] ? why : "the check failed", shown);
            if (type.drop) type.drop(value);
        }
        free(value);
    }
    running = NULL;
    if (result.ok && result.ran < chosen.min_cases) {
        result.ok = false;
        snprintf(result.message, sizeof result.message, "%s: only %d cases ran, wanted at least %d", name, result.ran,
                 chosen.min_cases);
    }
    return result;
}

/* ---- ready-made types ----------------------------------------------------- */

static int compare_int64(const void *a, const void *b) {
    int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return (x > y) - (x < y);
}
static void show_int64(const void *value, char *text, size_t room) {
    snprintf(text, room, "%" PRId64, *(const int64_t *)value);
}
/* Not-a-number equals itself, and is above every number from both sides. */
static int compare_double(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    if (x != x || y != y) return !(x != x && y != y);
    return (x > y) - (x < y);
}
static void show_double(const void *value, char *text, size_t room) {
    snprintf(text, room, "%.17g", *(const double *)value);
}
const tt_type tt_int64 = {sizeof(int64_t), compare_int64, show_int64, NULL};
const tt_type tt_double = {sizeof(double), compare_double, show_double, NULL};

/* ---- templates over one value --------------------------------------------- */

typedef struct {
    tt_type in, out;
    tt_function f, other, low, high;
    tt_generate cases;
    tt_check check;
    void (*change)(void *x);
    void (*act)(void *x);
    int64_t (*held)(void);
    bool (*same)(const void *a, const void *b);
    bool chains;
    int chained;
} one_value;

static bool plain_case(tt_random *rng, void *out, void *context) {
    return ((one_value *)context)->cases(rng, out);
}

/* f(copy of x), in new memory */
static void *apply(tt_function f, tt_type in, const void *x, tt_type out) {
    void *own = tt_twin(x, in.size), *result = tt_new(out.size);
    f(own, result);
    free(own);
    return result;
}

static bool expect_equal(tt_type type, const void *got, const void *want, const char *what, char *why) {
    if (tt_equal(type, got, want)) return true;
    char a[90], b[90];
    return tt_fail(why, "%s %s, not %s", what, tt_show(type, got, a, sizeof a), tt_show(type, want, b, sizeof b));
}

static bool run_for_all(void *x, void *context, uint64_t seed, char *why) {
    (void)seed;
    return ((one_value *)context)->check(x, x, why);
}
tt_result tt_for_all(tt_type in, tt_generate cases, tt_check check, const tt_options *options) {
    one_value c = {.in = in, .cases = cases, .check = check};
    return tt_run("for_all", in, plain_case, run_for_all, &c, options);
}

static bool run_postcondition(void *x, void *context, uint64_t seed, char *why) {
    one_value *c = context;
    (void)seed;
    void *got = apply(c->f, c->in, x, c->out);
    bool ok = c->check(x, got, why);
    if (!ok && !why[0]) {
        char text[90];
        tt_fail(why, "f(x) = %s fails the check", tt_show(c->out, got, text, sizeof text));
    }
    free(got);
    return ok;
}
tt_result tt_postcondition(tt_type in, tt_type out, tt_function f, tt_generate cases, tt_check holds,
                           const tt_options *options) {
    one_value c = {.in = in, .out = out, .f = f, .cases = cases, .check = holds};
    return tt_run("postcondition", in, plain_case, run_postcondition, &c, options);
}

static bool run_reference(void *x, void *context, uint64_t seed, char *why) {
    one_value *c = context;
    (void)seed;
    void *got = apply(c->f, c->in, x, c->out), *want = apply(c->other, c->in, x, c->out);
    bool ok = expect_equal(c->out, got, want, "got", why);
    free(got);
    free(want);
    return ok;
}
tt_result tt_matches_reference(tt_type in, tt_type out, tt_function f, tt_function reference, tt_generate cases,
                               const tt_options *options) {
    one_value c = {.in = in, .out = out, .f = f, .other = reference, .cases = cases};
    return tt_run("matches_reference", in, plain_case, run_reference, &c, options);
}

static bool run_metamorphic(void *x, void *context, uint64_t seed, char *why) {
    one_value *c = context;
    (void)seed;
    void *before = apply(c->f, c->in, x, c->out), *changed = tt_twin(x, c->in.size);
    c->change(changed);
    void *after = apply(c->f, c->in, changed, c->out);
    bool ok = c->check(before, after, why);
    if (!ok && !why[0]) {
        char a[90], b[90];
        tt_fail(why, "before the change %s, after %s", tt_show(c->out, before, a, sizeof a),
                tt_show(c->out, after, b, sizeof b));
    }
    free(before);
    free(changed);
    free(after);
    return ok;
}
tt_result tt_metamorphic(tt_type in, tt_type out, tt_function f, tt_generate cases, void (*change)(void *x),
                         tt_check expect, const tt_options *options) {
    one_value c = {.in = in, .out = out, .f = f, .cases = cases, .change = change, .check = expect};
    return tt_run("metamorphic", in, plain_case, run_metamorphic, &c, options);
}

static bool in_order_pair(tt_type type, const void *low, const void *high, const char *rule, char *why) {
    bool no_number = type.compare == compare_double && *(const double *)low != *(const double *)low;
    if (!no_number && type.compare(low, high) <= 0) return true;
    char a[80], b[80];
    return tt_fail(why, "%s: %s is above %s", rule, tt_show(type, low, a, sizeof a), tt_show(type, high, b, sizeof b));
}

static bool run_bounded(void *x, void *context, uint64_t seed, char *why) {
    one_value *c = context;
    (void)seed;
    void *got = apply(c->f, c->in, x, c->out);
    bool ok = true;
    if (c->low) {
        void *low = apply(c->low, c->in, x, c->out);
        ok = in_order_pair(c->out, low, got, "below the lower bound", why);
        free(low);
    }
    if (ok && c->high) {
        void *high = apply(c->high, c->in, x, c->out);
        ok = in_order_pair(c->out, got, high, "above the upper bound", why);
        free(high);
    }
    free(got);
    return ok;
}
tt_result tt_bounded(tt_type in, tt_type out, tt_function f, tt_generate cases, tt_function low, tt_function high,
                     const tt_options *options) {
    if (!low && !high) return tt_refuse("bounded", "pass low, high or both");
    if (!out.compare) return tt_refuse("bounded", "the result type needs a compare");
    one_value c = {.in = in, .out = out, .f = f, .cases = cases, .low = low, .high = high};
    return tt_run("bounded", in, plain_case, run_bounded, &c, options);
}

/* A case of several values in a row is shown as one block of bytes. */
static tt_type several(tt_type type, size_t count) {
    return (tt_type){type.size * count, NULL, NULL, NULL};
}
static const void *item_at(tt_type type, const void *items, int i) {
    return (const char *)items + type.size * (size_t)i;
}

static bool run_monotonic(void *pair, void *context, uint64_t seed, char *why) {
    one_value *c = context;
    (void)seed;
    void *a = apply(c->f, c->in, pair, c->out), *b = apply(c->f, c->in, item_at(c->in, pair, 1), c->out);
    bool ok = in_order_pair(c->out, a, b, "a <= b, but f(a) <= f(b) fails", why);
    free(a);
    free(b);
    return ok;
}
tt_result tt_monotonic(tt_type in, tt_type out, tt_function f, tt_generate pairs, const tt_options *options) {
    if (!out.compare) return tt_refuse("monotonic", "the result type needs a compare");
    one_value c = {.in = in, .out = out, .f = f, .cases = pairs};
    return tt_run("monotonic", several(in, 2), plain_case, run_monotonic, &c, options);
}

static bool run_idempotent(void *x, void *context, uint64_t seed, char *why) {
    one_value *c = context;
    (void)seed;
    void *once = apply(c->f, c->in, x, c->in), *twice = apply(c->f, c->in, once, c->in);
    bool ok = expect_equal(c->in, twice, once, "a second time gives", why);
    free(once);
    free(twice);
    return ok;
}
tt_result tt_idempotent(tt_type type, tt_function f, tt_generate cases, const tt_options *options) {
    one_value c = {.in = type, .f = f, .cases = cases};
    return tt_run("idempotent", type, plain_case, run_idempotent, &c, options);
}

static bool run_in_place(void *system, void *context, uint64_t seed, char *why) {
    one_value *c = context;
    (void)seed;
    void *first = tt_new(c->out.size), *second = tt_new(c->out.size);
    c->act(system);
    c->f(system, first);
    c->act(system);
    c->f(system, second);
    bool ok = expect_equal(c->out, second, first, "acting again leaves", why);
    free(first);
    free(second);
    return ok;
}
tt_result tt_idempotent_in_place(tt_type system, tt_type seen, tt_generate systems, void (*act)(void *system),
                                 tt_function observe, const tt_options *options) {
    one_value c = {.in = system, .out = seen, .f = observe, .cases = systems, .act = act};
    return tt_run("idempotent_in_place", system, plain_case, run_in_place, &c, options);
}

typedef struct {
    tt_type plain, coded;
    tt_function encode, decode;
} coding;
typedef struct {
    one_value base;   /* first, so that plain_case can read it */
    coding code;
} coded_value;

static bool run_round_trip(void *x, void *context, uint64_t seed, char *why) {
    coding *c = &((coded_value *)context)->code;
    (void)seed;
    void *coded = apply(c->encode, c->plain, x, c->coded), *back = apply(c->decode, c->coded, coded, c->plain);
    bool ok = expect_equal(c->plain, back, x, "came back as", why);
    free(coded);
    free(back);
    return ok;
}
tt_result tt_round_trip(tt_type plain, tt_type coded, tt_function encode, tt_function decode, tt_generate cases,
                        const tt_options *options) {
    coded_value c = {.base = {.cases = cases}, .code = {plain, coded, encode, decode}};
    return tt_run("round_trip", plain, plain_case, run_round_trip, &c, options);
}

static bool run_equivalence(void *triple, void *context, uint64_t seed, char *why) {
    one_value *c = context;
    (void)seed;
    const void *x = item_at(c->in, triple, 0), *y = item_at(c->in, triple, 1), *z = item_at(c->in, triple, 2);
    if (!c->same(x, x)) return tt_fail(why, "a is not the same as itself");
    bool xy = c->same(x, y);
    if (xy != c->same(y, x)) return tt_fail(why, "a ~ b is %d, but b ~ a is %d", xy, !xy);
    if (!c->chains || !xy || !c->same(y, z)) return true;
    if (tt_equal(c->in, x, y) || tt_equal(c->in, y, z) || tt_equal(c->in, x, z)) return true;
    c->chained++;
    return c->same(x, z) || tt_fail(why, "a ~ b and b ~ c, but not a ~ c");
}
tt_result tt_equivalence_relation(tt_type type, bool (*same)(const void *a, const void *b), tt_generate triples,
                                  bool chains, const tt_options *options) {
    one_value c = {.in = type, .cases = triples, .same = same, .chains = chains};
    tt_result result = tt_run("equivalence_relation", several(type, 3), plain_case, run_equivalence, &c, options);
    if (result.ok && chains && !c.chained)
        return tt_refuse("equivalence_relation", "no case had a ~ b ~ c with different values, so the chain rule "
                                                 "was never tested");
    return result;
}

static bool run_returned(void *x, void *context, uint64_t seed, char *why) {
    one_value *c = context;
    (void)seed;
    int64_t before = c->held();
    c->act(x);
    int64_t after = c->held();
    return after == before || tt_fail(why, "held %" PRId64 " before and %" PRId64 " after the use", before, after);
}
tt_result tt_resources_returned(tt_type in, void (*use)(void *x), int64_t (*held)(void), tt_generate cases,
                                const tt_options *options) {
    one_value c = {.in = in, .cases = cases, .act = use, .held = held};
    return tt_run("resources_returned", in, plain_case, run_returned, &c, options);
}

/* ---- never_crashes -------------------------------------------------------- */

static const int crash_signals[] = {SIGSEGV, SIGFPE, SIGILL, SIGABRT,
#ifdef SIGBUS
                                    SIGBUS,
#endif
};
enum { CRASHES = sizeof crash_signals / sizeof *crash_signals };
static jmp_buf crash_exit;

static void on_crash(int number) {
    longjmp(crash_exit, number);
}

static bool run_never_crashes(void *x, void *context, uint64_t seed, char *why) {
    one_value *c = context;
    (void)seed;
    void (*before[CRASHES])(int);
    void *own = tt_twin(x, c->in.size);
    for (int i = 0; i < CRASHES; i++) before[i] = signal(crash_signals[i], on_crash);
    int crashed = setjmp(crash_exit);
    if (!crashed) c->act(own);
    for (int i = 0; i < CRASHES; i++) signal(crash_signals[i], before[i]);
#ifndef _WIN32
    if (crashed) {   /* the signal stays blocked after a jump out of its handler */
        sigset_t all;
        sigfillset(&all);
        sigprocmask(SIG_UNBLOCK, &all, NULL);
    }
#endif
    free(own);
    const char *what = crashed == SIGSEGV ? "bad memory access"
                       : crashed == SIGFPE ? "bad arithmetic, such as division by zero"
                       : crashed == SIGABRT ? "abort or a failed assert" : "a crash";
    return !crashed || tt_fail(why, "%s (signal %d)", what, crashed);
}
tt_result tt_never_crashes(tt_type in, void (*f)(void *x), tt_generate cases, const tt_options *options) {
    one_value c = {.in = in, .cases = cases, .act = f};
    return tt_run("never_crashes", in, plain_case, run_never_crashes, &c, options);
}

/* ---- undoes --------------------------------------------------------------- */

typedef struct {
    tt_type state, argument, receipt, seen;
    tt_generate states, arguments;
    void (*do_)(void *, void *, void *);
    void (*undo)(void *, void *);
    tt_function observe;
    size_t argument_at;   /* where the argument starts, aligned for any type */
} undoing;

static bool undo_case(tt_random *rng, void *out, void *context) {
    undoing *c = context;
    return c->states(rng, out) && (!c->arguments || c->arguments(rng, (char *)out + c->argument_at));
}
static bool run_undoes(void *state, void *context, uint64_t seed, char *why) {
    undoing *c = context;
    (void)seed;
    void *before = tt_new(c->seen.size), *after = tt_new(c->seen.size), *receipt = tt_new(c->receipt.size);
    c->observe(state, before);
    c->do_(state, (char *)state + c->argument_at, receipt);
    c->undo(state, receipt);
    c->observe(state, after);
    bool ok = expect_equal(c->seen, after, before, "undoing leaves", why);
    if (c->state.drop) c->state.drop(state);
    free(before);
    free(after);
    free(receipt);
    return ok;
}
tt_result tt_undoes(tt_type state, tt_type argument, tt_type receipt, tt_type seen, tt_generate states,
                    tt_generate arguments, void (*do_)(void *, void *, void *), void (*undo)(void *, void *),
                    tt_function observe, const tt_options *options) {
    size_t unit = _Alignof(max_align_t), argument_at = (state.size + unit - 1) / unit * unit;
    undoing c = {state, argument, receipt, seen, states, arguments, do_, undo, observe, argument_at};
    return tt_run("undoes", (tt_type){argument_at + argument.size, NULL, NULL, NULL}, undo_case, run_undoes, &c,
                  options);
}

/* ---- lists ---------------------------------------------------------------- */

typedef struct {
    tt_type item, out;
    int room;
    tt_generate_list cases;
    void (*f)(void *items, int count, void *out);
    int (*rearrange)(void *items, int count, void *out, int room);
    bool (*walk)(tt_random *, void *, int *, void *, int *, int);
    bool moved;
} listing;

/* A list case: the count, then the items. */
typedef struct {
    int count, order_count;
    max_align_t items[];
} list_case;

static tt_type list_type(const listing *c, int lists) {
    return (tt_type){sizeof(list_case) + c->item.size * (size_t)c->room * (size_t)lists, NULL, NULL, NULL};
}
static bool make_list(tt_random *rng, void *out, void *context) {
    listing *c = context;
    list_case *list = out;
    list->count = c->cases(rng, list->items, c->room);
    return list->count >= 0;
}

static bool run_any_order(void *value, void *context, uint64_t seed, char *why) {
    listing *c = context;
    list_case *list = value;
    size_t bytes = c->item.size * (size_t)list->count;
    char *shuffled = tt_twin(list->items, bytes);
    void *a = tt_new(c->out.size), *b = tt_new(c->out.size), *swap = tt_new(c->item.size);
    tt_random rng = tt_seeded(seed ^ 0x5bd1e995);
    for (int i = list->count - 1; i > 0; i--) {
        void *one = shuffled + c->item.size * (size_t)i;
        void *other = shuffled + c->item.size * (size_t)tt_between(&rng, 0, i);
        memcpy(swap, one, c->item.size);
        memmove(one, other, c->item.size);
        memcpy(other, swap, c->item.size);
    }
    c->f(list->items, list->count, a);
    c->f(shuffled, list->count, b);
    bool ok = expect_equal(c->out, b, a, "after a shuffle", why);
    free(shuffled);
    free(a);
    free(b);
    free(swap);
    return ok;
}
static bool make_shuffled(tt_random *rng, void *out, void *context) {
    return make_list(rng, out, context) && ((list_case *)out)->count > 1;   /* one item has one order */
}
tt_result tt_order_independent(tt_type item, tt_type out, int room, tt_generate_list cases,
                               void (*f)(void *items, int count, void *out), const tt_options *options) {
    listing c = {.item = item, .out = out, .room = room, .cases = cases, .f = f};
    return tt_run("order_independent", list_type(&c, 1), make_shuffled, run_any_order, &c, options);
}

static bool run_nothing_lost(void *value, void *context, uint64_t seed, char *why) {
    listing *c = context;
    list_case *list = value;
    (void)seed;
    int room = c->room * 2 + 1;   /* so that invented items have somewhere to go */
    void *own = tt_twin(list->items, c->item.size * (size_t)list->count), *got = tt_new(c->item.size * (size_t)room);
    bool *used = tt_new((size_t)room), ok = true;
    int count = c->rearrange(own, list->count, got, room);
    c->moved = c->moved || list->count;
    if (count < 0 || count > room) ok = tt_fail(why, "f returned %d items for a room of %d", count, room);
    for (int i = 0; ok && i < list->count; i++) {
        int j = 0;
        while (j < count && (used[j] || !tt_equal(c->item, item_at(c->item, list->items, i), item_at(c->item, got, j))))
            j++;
        char text[90];
        if (j < count) used[j] = true;
        else ok = tt_fail(why, "lost %s", tt_show(c->item, item_at(c->item, list->items, i), text, sizeof text));
    }
    for (int j = 0; ok && j < count; j++) {
        char text[90];
        if (!used[j])
            ok = tt_fail(why, "invented or repeated %s", tt_show(c->item, item_at(c->item, got, j), text, sizeof text));
    }
    free(own);
    free(got);
    free(used);
    return ok;
}
tt_result tt_nothing_lost(tt_type item, int room, tt_generate_list cases,
                          int (*f)(void *items, int count, void *out, int room), const tt_options *options) {
    listing c = {.item = item, .room = room, .cases = cases, .rearrange = f};
    tt_result result = tt_run("nothing_lost", list_type(&c, 1), make_list, run_nothing_lost, &c, options);
    if (result.ok && !c.moved) return tt_refuse("nothing_lost", "every list was empty, so nothing was tested");
    return result;
}

static bool make_walk(tt_random *rng, void *out, void *context) {
    listing *c = context;
    list_case *list = out;
    char *order = (char *)list->items + c->item.size * (size_t)c->room;
    return c->walk(rng, list->items, &list->count, order, &list->order_count, c->room);
}
static bool run_in_order(void *value, void *context, uint64_t seed, char *why) {
    listing *c = context;
    list_case *list = value;
    const char *order = (const char *)list->items + c->item.size * (size_t)c->room;
    (void)seed;
    if (list->count < 0 || list->count > c->room || list->order_count < 0 || list->order_count > c->room)
        return tt_fail(why, "the walk gives a count below 0 or above the room");
    if (list->count && !list->order_count) return tt_fail(why, "reached %d items of an empty order", list->count);
    c->moved = c->moved || list->count;
    for (int i = 0; i < list->count; i++) {
        char what[60];
        snprintf(what, sizeof what, "position %d is", i);
        if (!expect_equal(c->item, item_at(c->item, list->items, i), item_at(c->item, order, i % list->order_count),
                          what, why))
            return false;
    }
    return true;
}
tt_result tt_in_order(tt_type item, int room,
                      bool (*walk)(tt_random *rng, void *reached, int *reached_count, void *order, int *order_count,
                                   int room),
                      const tt_options *options) {
    listing c = {.item = item, .room = room, .walk = walk};
    tt_result result = tt_run("in_order", list_type(&c, 2), make_walk, run_in_order, &c, options);
    if (result.ok && !c.moved) return tt_refuse("in_order", "no walk reached anything, so nothing was tested");
    return result;
}
