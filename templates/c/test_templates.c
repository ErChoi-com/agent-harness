/* Every template must accept correct code and catch a planted bug.
 *
 *     gcc -std=gnu11 -c rules.c steps.c failures.c threads.c
 *     gcc -std=gnu11 -include hooks.h -fsanitize-coverage=trace-pc -c test_templates.c
 *     gcc *.o -o test_templates -pthread -lm && ./test_templates
 */
#include "templates.h"

#include <inttypes.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, failures;

static void expect(bool ok, int line, const char *call, const char *message) {
    checks++;
    if (ok) return;
    failures++;
    printf("line %d: %.70s\n  %s\n", line, call, message);
}
static void holds(tt_result r, int line, const char *call) {
    expect(r.ok && r.ran > 0, line, call, r.ok ? "no case ran" : r.message);
}
static void breaks(tt_result r, const char *part, int line, const char *call) {
    expect(!r.ok && strstr(r.message, part), line, call, r.ok ? "the planted bug was not caught" : r.message);
}
#define HOLDS(...) holds((__VA_ARGS__), __LINE__, #__VA_ARGS__)
#define BREAKS(part, ...) breaks((__VA_ARGS__), part, __LINE__, #__VA_ARGS__)

#define IN(x) (*(const int64_t *)(x))
#define OUT(x) (*(int64_t *)(x))
#define FUNCTION(name, expression) \
    static void name(void *in, void *out) { int64_t x = IN(in); OUT(out) = (expression); }

static bool numbers(tt_random *rng, void *out) {
    OUT(out) = tt_between(rng, -1000, 1000);
    return true;
}
static bool no_case(tt_random *rng, void *out) {
    (void)rng, (void)out;
    return false;
}

/* ---- one call --------------------------------------------------------------- */

FUNCTION(magnitude, x < 0 ? -x : x)
FUNCTION(unchanged, x)
FUNCTION(clamped, x < 0 ? 0 : x > 100 ? 100 : x)
FUNCTION(half, x / 2)
FUNCTION(tenth, x / 10)
FUNCTION(last_digit, x % 10)
FUNCTION(triple, x * 3)
FUNCTION(thrice, x + x + x)
FUNCTION(capped_triple, x > 500 ? 1500 : x * 3)
FUNCTION(zero, x * 0)
FUNCTION(hundred, x * 0 + 100)
static int64_t calls_so_far;
FUNCTION(remembers, x + calls_so_far++)

static void root(void *in, void *out) { *(double *)out = sqrt((double)IN(in)); }
static void no_number(void *in, void *out) { (void)in; *(double *)out = NAN; }
static void always_100(void *in, void *out) { (void)in; *(double *)out = 100; }

static bool small_square(const void *x, const void *y, char *why) {
    (void)y, (void)why;
    return IN(x) * IN(x) <= 1000000;
}
static bool below_900(const void *x, const void *y, char *why) {
    (void)y;
    if (IN(x) >= 900) strcpy(why, "too large");
    return IN(x) < 900;
}
static bool not_negative(const void *x, const void *y, char *why) {
    (void)x, (void)why;
    return IN(y) >= 0;
}
static bool same_number(const void *a, const void *b, char *why) {
    (void)why;
    return IN(a) == IN(b);
}
static void negate(void *x) {
    OUT(x) = -OUT(x);
}
static bool rising_pair(tt_random *rng, void *out) {
    int64_t *pair = out;
    numbers(rng, &pair[0]);
    pair[1] = pair[0] + tt_between(rng, 0, 50);
    return true;
}
static bool small_triple(tt_random *rng, void *out) {
    for (int i = 0; i < 3; i++) ((int64_t *)out)[i] = tt_between(rng, 0, 30);
    return true;
}
static bool same_last_digit(const void *a, const void *b) { return IN(a) % 10 == IN(b) % 10; }
static bool close_by(const void *a, const void *b) { return llabs(IN(a) - IN(b)) <= 5; }
static bool not_above(const void *a, const void *b) { return IN(a) <= IN(b); }
static bool never_same(const void *a, const void *b) { return IN(a) < IN(b); }
static bool identical(const void *a, const void *b) { return IN(a) == IN(b); }

typedef struct {
    char text[24];
} word;
static const tt_type word_type = {sizeof(word), NULL, NULL, NULL};
static void to_text(void *in, void *out) { snprintf(((word *)out)->text, 24, "%" PRId64, IN(in)); }
static void to_text_without_sign(void *in, void *out) { snprintf(((word *)out)->text, 24, "%lld", llabs(IN(in))); }
static void from_text(void *in, void *out) { OUT(out) = strtoll(((word *)in)->text, NULL, 10); }

typedef struct {
    int64_t cells[4];
} row;
typedef struct {
    int64_t place, value;
} cell;
static const tt_type row_type = {sizeof(row), NULL, NULL, NULL}, cell_type = {sizeof(cell), NULL, NULL, NULL};
static bool rows(tt_random *rng, void *out) {
    for (int i = 0; i < 4; i++) ((row *)out)->cells[i] = tt_between(rng, 1, 9);
    return true;
}
static bool cells(tt_random *rng, void *out) {
    *(cell *)out = (cell){tt_between(rng, 0, 3), tt_between(rng, 10, 99)};
    return true;
}
static void write_cell(void *state, void *argument, void *receipt) {
    cell *c = argument;
    *(cell *)receipt = (cell){c->place, ((row *)state)->cells[c->place]};
    ((row *)state)->cells[c->place] = c->value;
}
static void put_back(void *state, void *receipt) {
    cell *c = receipt;
    ((row *)state)->cells[c->place] = c->value;
}
static void clear_cell(void *state, void *receipt) { ((row *)state)->cells[((cell *)receipt)->place] = 0; }
static void see_row(void *state, void *out) { *(row *)out = *(row *)state; }
static void sort_row(void *state) {
    int64_t *a = ((row *)state)->cells;
    for (int i = 0; i < 4; i++)
        for (int j = i + 1; j < 4; j++)
            if (a[j] < a[i]) {
                int64_t t = a[i];
                a[i] = a[j];
                a[j] = t;
            }
}
static void raise_row(void *state) { ((row *)state)->cells[0]++; }

static void test_one_call(void) {
    HOLDS(tt_for_all(tt_int64, numbers, small_square, NULL));
    BREAKS("too large", tt_for_all(tt_int64, numbers, below_900, NULL));
    BREAKS("only 0 cases", tt_for_all(tt_int64, no_case, small_square, NULL));
    HOLDS(tt_postcondition(tt_int64, tt_int64, magnitude, numbers, not_negative, NULL));
    BREAKS("fails the check", tt_postcondition(tt_int64, tt_int64, unchanged, numbers, not_negative, NULL));
    HOLDS(tt_matches_reference(tt_int64, tt_int64, triple, thrice, numbers, NULL));
    BREAKS("got 1500", tt_matches_reference(tt_int64, tt_int64, capped_triple, triple, numbers, NULL));
    BREAKS("got", tt_matches_reference(tt_int64, tt_int64, remembers, remembers, numbers, NULL));
    HOLDS(tt_metamorphic(tt_int64, tt_int64, magnitude, numbers, negate, same_number, NULL));
    BREAKS("after", tt_metamorphic(tt_int64, tt_int64, unchanged, numbers, negate, same_number, NULL));
    HOLDS(tt_bounded(tt_int64, tt_int64, clamped, numbers, zero, hundred, NULL));
    BREAKS("below the lower", tt_bounded(tt_int64, tt_int64, unchanged, numbers, zero, NULL, NULL));
    BREAKS("above the upper", tt_bounded(tt_int64, tt_int64, unchanged, numbers, NULL, hundred, NULL));
    BREAKS("pass low", tt_bounded(tt_int64, tt_int64, unchanged, numbers, NULL, NULL, NULL));
    HOLDS(tt_monotonic(tt_int64, tt_int64, tenth, rising_pair, NULL));
    BREAKS("f(a) <= f(b) fails", tt_monotonic(tt_int64, tt_int64, last_digit, rising_pair, NULL));
    BREAKS("above the upper", tt_bounded(tt_int64, tt_double, root, numbers, NULL, always_100, NULL));
    BREAKS("f(a) <= f(b) fails", tt_monotonic(tt_int64, tt_double, root, rising_pair, NULL));
    BREAKS("f(a) <= f(b) fails", tt_monotonic(tt_int64, tt_double, no_number, rising_pair, NULL));
    HOLDS(tt_matches_reference(tt_int64, tt_double, no_number, no_number, numbers, NULL));
    HOLDS(tt_idempotent(tt_int64, clamped, numbers, NULL));
    BREAKS("a second time", tt_idempotent(tt_int64, half, numbers, NULL));
    HOLDS(tt_idempotent_in_place(row_type, row_type, rows, sort_row, see_row, NULL));
    BREAKS("acting again", tt_idempotent_in_place(row_type, row_type, rows, raise_row, see_row, NULL));
    HOLDS(tt_round_trip(tt_int64, word_type, to_text, from_text, numbers, NULL));
    BREAKS("came back as", tt_round_trip(tt_int64, word_type, to_text_without_sign, from_text, numbers, NULL));
    HOLDS(tt_undoes(row_type, cell_type, cell_type, row_type, rows, cells, write_cell, put_back, see_row, NULL));
    BREAKS("undoing leaves",
           tt_undoes(row_type, cell_type, cell_type, row_type, rows, cells, write_cell, clear_cell, see_row, NULL));
    HOLDS(tt_equivalence_relation(tt_int64, same_last_digit, small_triple, true, NULL));
    HOLDS(tt_equivalence_relation(tt_int64, close_by, small_triple, false, NULL));
    BREAKS("not a ~ c", tt_equivalence_relation(tt_int64, close_by, small_triple, true, NULL));
    BREAKS("b ~ a is", tt_equivalence_relation(tt_int64, not_above, small_triple, true, NULL));
    BREAKS("itself", tt_equivalence_relation(tt_int64, never_same, small_triple, true, NULL));
    BREAKS("never tested", tt_equivalence_relation(tt_int64, identical, small_triple, true, NULL));

    tt_result first = tt_for_all(tt_int64, numbers, below_900, NULL);
    tt_options only = {strtoull(strstr(first.message, "seed ") + 5, NULL, 10), 1, 0};
    tt_result again = tt_for_all(tt_int64, numbers, below_900, &only);
    expect(!again.ok && strcmp(first.message, again.message) == 0, __LINE__, "replaying a seed", again.message);
}

/* ---- lists ------------------------------------------------------------------ */

static int some_numbers(tt_random *rng, void *items, int room) {
    int count = (int)tt_between(rng, 0, room);
    for (int i = 0; i < count; i++) ((int64_t *)items)[i] = tt_between(rng, 0, 20);
    return count;
}
static int empty_list(tt_random *rng, void *items, int room) {
    (void)rng, (void)items, (void)room;
    return 0;
}
static int one_number(tt_random *rng, void *items, int room) {
    (void)room;
    numbers(rng, items);
    return 1;
}
static void largest(void *items, int count, void *out) {
    for (int i = 0; i < count; i++)
        if (((int64_t *)items)[i] > OUT(out)) OUT(out) = ((int64_t *)items)[i];
}
static void first_item(void *items, int count, void *out) {
    if (count) OUT(out) = *(int64_t *)items;
}
static int reversed(void *items, int count, void *out, int room) {
    (void)room;
    for (int i = 0; i < count; i++) ((int64_t *)out)[i] = ((int64_t *)items)[count - 1 - i];
    return count;
}
static int all_but_last(void *items, int count, void *out, int room) {
    int kept = reversed(items, count, out, room);
    return kept > 3 ? kept - 1 : kept;
}
static int last_twice(void *items, int count, void *out, int room) {
    reversed(items, count, out, room);
    if (count) ((int64_t *)out)[count] = *(int64_t *)items;
    return count ? count + 1 : 0;
}

/* Walks round `order` in parts. A walk that forgets its place starts each part at the front. */
static bool walk_in_parts(tt_random *rng, int64_t *reached, int *reached_count, int64_t *order, int *order_count,
                          int room, bool remembers_place) {
    int place = 0;
    *order_count = (int)tt_between(rng, 2, 6);
    for (int i = 0; i < *order_count; i++) order[i] = 100 + i;
    while (*reached_count + 4 <= room) {
        int part = (int)tt_between(rng, 1, 4);
        if (!remembers_place) place = 0;
        for (int i = 0; i < part; i++) reached[(*reached_count)++] = order[place++ % *order_count];
    }
    return true;
}
static bool good_walk(tt_random *rng, void *reached, int *n, void *order, int *m, int room) {
    return walk_in_parts(rng, reached, n, order, m, room, true);
}
static bool forgetful_walk(tt_random *rng, void *reached, int *n, void *order, int *m, int room) {
    return walk_in_parts(rng, reached, n, order, m, room, false);
}
static bool negative_walk(tt_random *rng, void *reached, int *n, void *order, int *m, int room) {
    good_walk(rng, reached, n, order, m, room);
    *n = -1;
    return true;
}
static bool idle_walk(tt_random *rng, void *reached, int *n, void *order, int *m, int room) {
    good_walk(rng, reached, n, order, m, room);
    *n = 0;
    return true;
}

static void test_lists(void) {
    HOLDS(tt_order_independent(tt_int64, tt_int64, 8, some_numbers, largest, NULL));
    BREAKS("after a shuffle", tt_order_independent(tt_int64, tt_int64, 8, some_numbers, first_item, NULL));
    BREAKS("only 0 cases", tt_order_independent(tt_int64, tt_int64, 8, one_number, first_item, NULL));
    HOLDS(tt_nothing_lost(tt_int64, 8, some_numbers, reversed, NULL));
    BREAKS("lost", tt_nothing_lost(tt_int64, 8, some_numbers, all_but_last, NULL));
    BREAKS("invented or repeated", tt_nothing_lost(tt_int64, 8, some_numbers, last_twice, NULL));
    BREAKS("every list was empty", tt_nothing_lost(tt_int64, 8, empty_list, reversed, NULL));
    HOLDS(tt_in_order(tt_int64, 30, good_walk, NULL));
    BREAKS("below 0", tt_in_order(tt_int64, 30, negative_walk, NULL));
    BREAKS("position", tt_in_order(tt_int64, 30, forgetful_walk, NULL));
    BREAKS("nothing was tested", tt_in_order(tt_int64, 30, idle_walk, NULL));
}

/* ---- many steps: one small list, with bugs to switch on ----------------------- */

typedef enum {
    SOUND, ZERO_IS_MISSING, SHORT_KEYS, SHORT_TOTALS, NO_NEGATIVE_KEYS, SILENTLY_FULL, KEEPS_TWICE, FORGETS_REMOVE, KEEPS_FIRST_VALUE, REOPEN_LOSES_LAST, UNLOCKED
} bug;
static bug planted;

typedef struct {
    pthread_mutex_t lock;
    int count;
    int64_t keys[200], values[200];
} store;

static void *new_store(void) {
    store *s = calloc(1, sizeof *s);
    pthread_mutex_init(&s->lock, NULL);
    return s;
}
static void drop_store(void *thing) {
    pthread_mutex_destroy(&((store *)thing)->lock);
    free(thing);
}
static void *reopen_store(void *thing) {
    store *s = thing;
    if (planted == REOPEN_LOSES_LAST && s->count) s->count--;
    return thing;
}
static const tt_thing a_store = {new_store, drop_store, NULL, reopen_store};
static const tt_thing a_running_store = {new_store, drop_store, NULL, NULL};

static void lock(store *s) {
    if (planted != UNLOCKED) pthread_mutex_lock(&s->lock);
}
static void unlock(store *s) {
    if (planted != UNLOCKED) pthread_mutex_unlock(&s->lock);
}
static int find(store *s, int64_t key) {
    int i = 0;
    while (i < s->count && (planted == SHORT_KEYS ? (int32_t)s->keys[i] != (int32_t)key : s->keys[i] != key)) i++;
    return i;
}
static void take(store *s, int i) {
    if (i >= s->count) return;
    s->count--;
    for (; i < s->count; i++) {
        s->keys[i] = s->keys[i + 1];
        s->values[i] = s->values[i + 1];
    }
}
static void put(void *thing, int64_t key, int64_t value) {
    store *s = thing;
    if (planted == NO_NEGATIVE_KEYS && key < 0) return;
    lock(s);
    int i = planted == KEEPS_TWICE ? s->count : find(s, key);
    bool fresh = i == s->count;
    if (!(fresh && planted == SILENTLY_FULL && s->count >= 16)) {
        s->keys[i] = key;
        if (fresh || planted != KEEPS_FIRST_VALUE) s->values[i] = value;
        if (fresh) s->count = i + 1;
    }
    unlock(s);
}
static bool get(void *thing, int64_t key, int64_t *value) {
    store *s = thing;
    lock(s);
    int i = find(s, key);
    bool found = i < s->count;
    if (found) *value = s->values[i];
    if (found && planted == ZERO_IS_MISSING && !*value) found = false;
    unlock(s);
    return found;
}
static void take_key(void *thing, int64_t key) {
    store *s = thing;
    lock(s);
    if (planted != FORGETS_REMOVE) take(s, find(s, key));
    unlock(s);
}
static int64_t size(void *thing) {
    store *s = thing;
    lock(s);
    int64_t count = s->count;
    unlock(s);
    return count;
}
static void add(void *thing, int64_t key) { put(thing, key, 1); }
static bool contains(void *thing, int64_t key) {
    int64_t ignored;
    return get(thing, key, &ignored);
}
static void count_up(void *thing, int64_t key, int64_t amount) {
    store *s = thing;
    lock(s);
    int i = find(s, key);
    if (i == s->count) {
        s->keys[i] = key;
        s->values[i] = 0;
        s->count = i + 1;
    }
    s->values[i] += planted == SILENTLY_FULL && s->values[i] > 900 ? 0 : amount;
    if (planted == SHORT_TOTALS) s->values[i] = (int32_t)s->values[i];
    unlock(s);
}
static int64_t total(void *thing, int64_t key) {
    int64_t value = 0;
    get(thing, key, &value);
    return value;
}
static void push(void *thing, int64_t item) {
    store *s = thing;
    lock(s);
    s->keys[s->count++] = item;
    unlock(s);
}
static bool pop_at(store *s, int which, int64_t *item) {
    bool any = s->count > 0;
    if (any) {
        *item = s->keys[which];
        take(s, which);
    }
    return any;
}
static bool pop_first(void *thing, int64_t *item) {
    store *s = thing;
    lock(s);
    bool any = pop_at(s, 0, item);
    unlock(s);
    return any;
}
static bool pop_last(void *thing, int64_t *item) { return pop_at(thing, ((store *)thing)->count - 1, item); }
static bool pop_smallest(void *thing, int64_t *item) {
    store *s = thing;
    int least = 0;
    for (int i = 1; i < s->count; i++)
        if (s->keys[i] < s->keys[least]) least = i;
    return pop_at(s, least, item);
}
static const tt_set_calls set_calls = {add, take_key, contains, size};
static const tt_map_calls map_calls = {put, get, take_key, size};
static const tt_counter_calls counter_calls = {count_up, total, take_key};
static const tt_queue_calls first_in = {push, pop_first, size, TT_FIRST_IN_FIRST_OUT};
static const tt_queue_calls last_in = {push, pop_last, size, TT_LAST_IN_FIRST_OUT};
static const tt_queue_calls smallest = {push, pop_smallest, size, TT_SMALLEST_FIRST};
static const tt_queue_calls wrong_way = {push, pop_last, size, TT_FIRST_IN_FIRST_OUT};

/* stateful with an own model: a door that counts who is inside */
static void *new_number(void) { return calloc(1, sizeof(int64_t)); }
static void *copy_number(const void *n) {
    void *copy = new_number();
    OUT(copy) = IN(n);
    return copy;
}
static void enter(void *n, void *a, void *r, const void *c) { (void)a, (void)c; OUT(r) = ++OUT(n); }
static void leave(void *n, void *a, void *r, const void *c) { (void)a, (void)c; OUT(r) = OUT(n) > 0 ? --OUT(n) : 0; }
static void leave_unchecked(void *n, void *a, void *r, const void *c) { (void)a, (void)c; OUT(r) = --OUT(n); }
static void quiet(void *n, void *a, void *r, const void *c) { (void)n, (void)a, (void)r, (void)c; }

static void test_steps(void) {
    const tt_type none = {0, NULL, NULL, NULL};
    const tt_thing number = {new_number, free, NULL, NULL};
    const tt_step door[] = {{"enter", none, NULL, tt_int64, enter, enter, NULL},
                            {"leave", none, NULL, tt_int64, leave, leave, NULL}};
    const tt_step broken[] = {door[0], {"leave", none, NULL, tt_int64, leave_unchecked, leave, NULL}};
    const tt_step silent[] = {{"quiet", none, NULL, none, enter, quiet, NULL}};
    HOLDS(tt_stateful(number, number, door, 2, same_number, NULL));
    BREAKS("leave gave -1", tt_stateful(number, number, broken, 2, NULL, NULL));
    const tt_step skipped[] = {{"leave", tt_int64, no_case, tt_int64, leave_unchecked, leave, NULL}};
    BREAKS("every step was skipped", tt_stateful(number, number, skipped, 1, NULL, NULL));
    BREAKS("no step could be drawn", tt_linearizable(number, (tt_textbook){"none", {new_number, free, copy_number, NULL},
                                                     {skipped[0]}, 1, {0, 0}, {0, 0}}, 5, NULL));
    BREAKS("nothing would be tested", tt_stateful(number, number, silent, 1, NULL, NULL));

    const tt_textbook books[] = {tt_a_set(&set_calls),   tt_a_map(&map_calls), tt_a_counter(&counter_calls),
                                 tt_a_queue(&first_in), tt_a_queue(&last_in), tt_a_queue(&smallest)};
    planted = SOUND;
    for (int i = 0; i < 6; i++) HOLDS(tt_behaves_like(a_store, books[i], NULL));
    BREAKS("pop gave", tt_behaves_like(a_store, tt_a_queue(&wrong_way), NULL));
    planted = SILENTLY_FULL;
    for (int i = 0; i < 3; i++) BREAKS("the model", tt_behaves_like(a_store, books[i], NULL));
    planted = ZERO_IS_MISSING;
    BREAKS("the model", tt_behaves_like(a_store, books[1], NULL));
    planted = SHORT_KEYS;
    for (int i = 0; i < 3; i++) BREAKS("the model", tt_behaves_like(a_store, books[i], NULL));
    planted = SHORT_TOTALS;
    BREAKS("get gave", tt_behaves_like(a_store, books[2], NULL));
    planted = NO_NEGATIVE_KEYS;
    BREAKS("the model", tt_behaves_like(a_store, books[1], NULL));
    tt_textbook narrow = books[1];
    narrow.keys = (tt_range){0, 1000};
    HOLDS(tt_behaves_like(a_store, narrow, NULL));
    planted = KEEPS_TWICE;
    for (int i = 0; i < 2; i++) BREAKS("the model", tt_behaves_like(a_store, books[i], NULL));
    planted = FORGETS_REMOVE;
    for (int i = 0; i < 3; i++) BREAKS("the model", tt_behaves_like(a_store, books[i], NULL));
    planted = KEEPS_FIRST_VALUE;
    BREAKS("get gave", tt_behaves_like(a_store, books[1], NULL));
    planted = REOPEN_LOSES_LAST;
    for (int i = 0; i < 6; i++) BREAKS("reopen", tt_behaves_like(a_store, books[i], NULL));
    planted = SOUND;
}

/* ---- failures --------------------------------------------------------------- */

static volatile int64_t sink;
static int64_t *volatile nowhere;
static void safe_division(void *x) { sink = IN(x) ? 1000 / IN(x) : 0; }
static void division(void *x) { sink = 1000 / (IN(x) / 100); }
static void bad_pointer(void *x) { if (IN(x) > 900) sink = *nowhere; }
static void gives_up(void *x) { if (IN(x) > 900) abort(); }

typedef struct {
    char text[40];
} note;
static const tt_type note_type = {sizeof(note), NULL, NULL, NULL};

static bool two_notes(tt_random *rng, void *out) {
    note *n = out;
    snprintf(n[0].text, 40, "old %020" PRId64, tt_between(rng, 0, 1000));
    snprintf(n[1].text, 40, "new %020" PRId64, tt_between(rng, 0, 1000));
    return true;
}
static bool same_notes(tt_random *rng, void *out) {
    two_notes(rng, out);
    ((note *)out)[1] = ((note *)out)[0];
    return true;
}
static const char *file_in(const char *folder, const char *name) {
    static char paths[2][600];
    static int next;
    next = !next;
    snprintf(paths[next], sizeof paths[next], "%s/%s", folder, name);
    return paths[next];
}
static bool write_note(const char *path, const note *n, bool checked) {
    FILE *file = fopen(path, "wb");
    if (!file) return false;
    bool ok = fprintf(file, "%s\n", n->text) > 0;
    ok = fclose(file) == 0 && ok;
    return ok || !checked;
}
static bool read_note(const char *path, note *n) {
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    size_t length = fread(n->text, 1, sizeof n->text - 1, file);
    fclose(file);
    n->text[length] = 0;
    return true;
}
/* Safe also where rename cannot replace a file: between the two steps the new file is whole. */
static bool replace_note(const char *folder, const note *n, bool checked) {
    const char *path = file_in(folder, "note"), *fresh = file_in(folder, "note.new");
    if (!write_note(fresh, n, checked)) return false;
    remove(path);
    return rename(fresh, path) == 0;
}
static bool save_safely(const char *folder, const void *n) { return replace_note(folder, n, true); }
static bool save_unchecked(const char *folder, const void *n) { return replace_note(folder, n, false); }
static bool save_in_place(const char *folder, const void *n) { return write_note(file_in(folder, "note"), n, true); }
static bool save_and_claim(const char *folder, const void *n) { return save_safely(folder, n), true; }
static bool save_nothing(const char *folder, const void *n) { (void)folder, (void)n; return true; }
static bool save_once(const char *folder, const void *n) {   /* a lock file that a killed save leaves behind */
    const char *path = file_in(folder, "lock");
    FILE *there = fopen(path, "rb");
    if (there) return fclose(there), false;
    FILE *made = fopen(path, "wb");
    if (!made) return false;
    fclose(made);
    bool saved = save_safely(folder, n);
    remove(file_in(folder, "lock"));
    return saved;
}
static bool save_locked(const char *folder, const void *n) {
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&lock);
    bool saved = save_safely(folder, n);
    pthread_mutex_unlock(&lock);
    return saved;
}
static bool save_beside_a_reader(const char *folder, const void *n) {
    FILE *old = fopen(file_in(folder, "note"), "rb");
    bool written = write_note(file_in(folder, "note.new"), n, true);
    if (old) fclose(old);
    if (!written) return false;
    remove(file_in(folder, "note"));
    return rename(file_in(folder, "note.new"), file_in(folder, "note")) == 0;
}
static bool save_checked_by_ferror(const char *folder, const void *n) {
    FILE *file = fopen(file_in(folder, "note.new"), "wb");
    if (!file) return false;
    fprintf(file, "%s\n", ((const note *)n)->text);
    fflush(file);
    bool bad = ferror(file) != 0;
    fclose(file);
    if (bad) return false;
    remove(file_in(folder, "note"));
    return rename(file_in(folder, "note.new"), file_in(folder, "note")) == 0;
}
/* Two places in one file; its last byte says which one counts. */
static bool save_in_the_other_slot(const char *folder, const void *n) {
    const char *path = file_in(folder, "slots");
    const long last = 2 * (long)sizeof(note);
    FILE *file = fopen(path, "r+b");
    if (!file) {
        char blank[2 * sizeof(note) + 1] = {0};
        file = fopen(path, "w+b");
        if (!file) return false;
        fwrite(blank, 1, sizeof blank, file);
    }
    fseek(file, last, SEEK_SET);
    int other = fgetc(file) != 1;
    fseek(file, other * (long)sizeof(note), SEEK_SET);
    bool ok = fwrite(n, sizeof(note), 1, file) == 1;
    ok = fflush(file) == 0 && ok;
    if (ok) {
        fseek(file, last, SEEK_SET);
        ok = fputc(other, file) != EOF;
    }
    return fclose(file) == 0 && ok;
}
static bool load_slot(const char *folder, void *n) {
    FILE *file = fopen(file_in(folder, "slots"), "rb");
    if (!file) return false;
    fseek(file, 2 * (long)sizeof(note), SEEK_SET);
    int which = fgetc(file);
    fseek(file, which * (long)sizeof(note), SEEK_SET);
    bool ok = which >= 0 && fread(n, sizeof(note), 1, file) == 1;
    fclose(file);
    return ok;
}
/* The new name points to a file that is not written yet. */
static bool save_renamed_too_early(const char *folder, const void *n) {
    FILE *file = fopen(file_in(folder, "note.new"), "wb");
    if (!file) return false;
    fprintf(file, "%s\n", ((const note *)n)->text);
    bool moved = rename(file_in(folder, "note.new"), file_in(folder, "note")) == 0;
    return fclose(file) == 0 && moved;
}
static bool load_note(const char *folder, void *n) {
    return read_note(file_in(folder, "note"), n) || read_note(file_in(folder, "note.new"), n);
}
static bool load_same(const char *folder, void *n) { (void)folder; return strcpy(((note *)n)->text, "x"), true; }

typedef bool (*worker)(int item, int64_t *result);
static void run_all(worker work, int count, bool *done, int64_t *results) {
    for (int i = 0; i < count; i++) done[i] = work(i, &results[i]);
}
static void run_until_failure(worker work, int count, bool *done, int64_t *results) {
    for (int i = 0; i < count && (done[i] = work(i, &results[i])); i++) continue;
}
static void run_and_claim(worker work, int count, bool *done, int64_t *results) {
    for (int i = 0; i < count; i++) {
        work(i, &results[i]);
        done[i] = true;
    }
}

static void test_failures(void) {
    HOLDS(tt_never_crashes(tt_int64, safe_division, numbers, NULL));
    BREAKS("bad arithmetic", tt_never_crashes(tt_int64, division, numbers, NULL));
    BREAKS("bad memory access", tt_never_crashes(tt_int64, bad_pointer, numbers, NULL));
    BREAKS("abort", tt_never_crashes(tt_int64, gives_up, numbers, NULL));
    HOLDS(tt_never_crashes(tt_int64, safe_division, numbers, NULL));

    HOLDS(tt_survives_faults(note_type, save_safely, load_note, two_notes, false, NULL));
    HOLDS(tt_survives_faults(note_type, save_and_claim, load_note, two_notes, true, NULL));
    HOLDS(tt_survives_faults(note_type, save_locked, load_note, two_notes, false, NULL));
    HOLDS(tt_survives_faults(note_type, save_beside_a_reader, load_note, two_notes, false, NULL));
    HOLDS(tt_survives_faults(note_type, save_checked_by_ferror, load_note, two_notes, false, NULL));
    HOLDS(tt_survives_faults(note_type, save_in_the_other_slot, load_slot, two_notes, false, NULL));
    BREAKS("survives_faults broken", tt_survives_faults(note_type, save_renamed_too_early, load_note, two_notes, false,
                                                        NULL));
    BREAKS("the process killed", tt_survives_faults(note_type, save_in_place, load_note, two_notes, false, NULL));
    BREAKS("the disk full", tt_survives_faults(note_type, save_unchecked, load_note, two_notes, false, NULL));
    BREAKS("returned true", tt_survives_faults(note_type, save_and_claim, load_note, two_notes, false, NULL));
    BREAKS("saving again", tt_survives_faults(note_type, save_once, load_note, two_notes, false, NULL));
    BREAKS("no file that hooks.h sees", tt_survives_faults(note_type, save_nothing, load_same, two_notes, false, NULL));
    BREAKS("load the same", tt_survives_faults(note_type, save_safely, load_note, same_notes, false, NULL));

    HOLDS(tt_spares_the_rest(run_all, NULL));
    BREAKS("is lost", tt_spares_the_rest(run_until_failure, NULL));
    BREAKS("counts as done", tt_spares_the_rest(run_and_claim, NULL));
}

/* ---- waste ------------------------------------------------------------------ */

static int64_t taken;
static int64_t held(void) { return taken; }
static void take_and_return(void *x) { (void)x; taken++; taken--; }
static void return_if_positive(void *x) { taken++; if (IN(x) > 0) taken--; }

static void clean(void *x) {
    char *a = malloc(100 + (size_t)llabs(IN(x))), *b = strdup("text");
    a = realloc(a, 5000);
    free(a);
    free(b);
}
static void leaky(void *x) {
    char *a = malloc(100);
    if (IN(x) % 4) free(a);
    else sink = (int64_t)(intptr_t)a;
}
static void fills_a_cache(void *x) {
    static void *cache[10];
    void **slot = &cache[llabs(IN(x)) % 10];
    if (!*slot) *slot = malloc(1000);
}

static int64_t cache[2001];
static bool cached[2001];
static int64_t expensive(int64_t x) { tt_called(&x, sizeof x); return x * 2; }
static void ask_twice(void *x) { sink = expensive(IN(x)) + expensive(IN(x)); }
static void ask_cached(void *x) {
    int64_t i = IN(x) + 1000;
    for (int n = 0; n < 2; n++) {
        if (!cached[i]) cache[i] = expensive(IN(x));
        cached[i] = true;
        sink = cache[i];
    }
}

static void test_waste(void) {
    HOLDS(tt_resources_returned(tt_int64, take_and_return, held, numbers, NULL));
    BREAKS("held 0 before", tt_resources_returned(tt_int64, return_if_positive, held, numbers, NULL));
    HOLDS(tt_no_leak(tt_int64, clean, numbers, 0, NULL));
    HOLDS(tt_no_leak(tt_int64, fills_a_cache, numbers, 0, NULL));
    BREAKS("each use keeps", tt_no_leak(tt_int64, leaky, numbers, 0, NULL));
    HOLDS(tt_no_leak(tt_int64, leaky, numbers, 100, NULL));
    BREAKS("saw no memory", tt_no_leak(tt_int64, safe_division, numbers, 0, NULL));
    BREAKS("skipped", tt_no_leak(tt_int64, clean, no_case, 0, NULL));
    for (int64_t i = -1000; i <= 1000; i++) ask_twice(&i);   /* made before the template starts, so not counted */
    HOLDS(tt_calls_at_most(tt_int64, ask_cached, numbers, 1, NULL));
    HOLDS(tt_calls_at_most(tt_int64, ask_twice, numbers, 2, NULL));
    BREAKS("called 2 times", tt_calls_at_most(tt_int64, ask_twice, numbers, 1, NULL));
    BREAKS("never called", tt_calls_at_most(tt_int64, clean, numbers, 1, NULL));
}

/* ---- threads ---------------------------------------------------------------- */

typedef struct {
    pthread_mutex_t a, b;
    volatile int64_t sum;
} account;
static void *new_account(void) {
    account *t = calloc(1, sizeof *t);
    pthread_mutex_init(&t->a, NULL);
    pthread_mutex_init(&t->b, NULL);
    return t;
}
static const tt_thing an_account = {new_account, free, NULL, NULL};
static bool all_added(const void *thing, const void *items, char *why) {
    (void)why;
    return ((const account *)thing)->sum == *(const int *)items;
}
static void add_locked(void *thing, int item) {
    account *t = thing;
    (void)item;
    pthread_mutex_lock(&t->a);
    tt_enter();
    int64_t sum = t->sum;
    t->sum = sum + 1;
    tt_leave();
    pthread_mutex_unlock(&t->a);
}
static int64_t plus_one(int64_t x) { return x + 1; }
static void add_unlocked(void *thing, int item) {
    account *t = thing;
    (void)item;
    t->sum = plus_one(t->sum);
}
static void add_outside_the_limit(void *thing, int item) {
    (void)item;
    tt_enter();
    __atomic_fetch_add(&((account *)thing)->sum, 1, __ATOMIC_SEQ_CST);
    tt_leave();
}
static void add_crosswise(void *thing, int item) {
    account *t = thing;
    pthread_mutex_t *one = item % 2 ? &t->a : &t->b, *other = item % 2 ? &t->b : &t->a;
    pthread_mutex_lock(one);
    sched_yield();
    pthread_mutex_lock(other);
    t->sum++;
    pthread_mutex_unlock(other);
    pthread_mutex_unlock(one);
}

/* One worker thread. A waiting task goes to the back of the line, or behind everything that ever comes. */
typedef struct {
    pthread_mutex_t lock;
    pthread_cond_t changed;
    pthread_t thread;
    bool closing;
    int count;
    struct {
        void (*task)(void *);
        void *argument;
        bool waiting;
    } line[64];
} pool;
static bool rivals_first;
static void *work(void *thing) {
    pool *p = thing;
    pthread_mutex_lock(&p->lock);
    while (!p->closing) {
        int next = 0;
        while (rivals_first && next < p->count - 1 && p->line[next].waiting) next++;
        if (!p->count) {
            pthread_cond_wait(&p->changed, &p->lock);
            continue;
        }
        void (*task)(void *) = p->line[next].task;
        void *argument = p->line[next].argument;
        p->count--;
        memmove(&p->line[next], &p->line[next + 1], sizeof p->line[0] * (size_t)(p->count - next));
        pthread_mutex_unlock(&p->lock);
        task(argument);
        pthread_mutex_lock(&p->lock);
    }
    pthread_mutex_unlock(&p->lock);
    return NULL;
}
static void *new_pool(void) {
    pool *p = calloc(1, sizeof *p);
    pthread_mutex_init(&p->lock, NULL);
    pthread_cond_init(&p->changed, NULL);
    pthread_create(&p->thread, NULL, work, p);
    return p;
}
static void drop_pool(void *thing) {
    pool *p = thing;
    pthread_mutex_lock(&p->lock);
    p->closing = true;
    pthread_cond_signal(&p->changed);
    pthread_mutex_unlock(&p->lock);
    pthread_join(p->thread, NULL);
    free(p);
}
static void wait_forever(void *thing) {
    (void)thing;
    for (;;) sched_yield();
}
static void submit(void *thing, bool waiting, void (*task)(void *), void *argument) {
    pool *p = thing;
    pthread_mutex_lock(&p->lock);
    p->line[p->count].task = task;
    p->line[p->count].argument = argument;
    p->line[p->count++].waiting = waiting;
    pthread_cond_signal(&p->changed);
    pthread_mutex_unlock(&p->lock);
}
static void submit_nothing(void *thing, bool waiting, void (*task)(void *), void *argument) {
    (void)thing, (void)waiting, (void)task, (void)argument;
}
static void submit_and_wait(void *thing, bool waiting, void (*task)(void *), void *argument) {
    if (waiting) wait_forever(thing);
    submit(thing, waiting, task, argument);
}

static void run_it_and_hang(void *thing, bool waiting, void (*task)(void *), void *argument) {
    if (waiting) {
        task(argument);
        wait_forever(thing);
    }
    submit(thing, waiting, task, argument);
}

static void quick(void *x) { sink = IN(x); }
static void sometimes_endless(void *x) {
    if (IN(x) > 900) wait_forever(x);
}

static int dropped;
static void drop_counted(void *value) { (void)value, dropped++; }

static void test_threads(void) {
    const tt_options few = {0, 20, 0}, many = {0, 2000, 0}, one = {0, 1, 0};
    HOLDS(tt_safe_under_threads(an_account, add_locked, 40, 4, all_added, 1, 10, &few));
    BREAKS("the result is wrong", tt_safe_under_threads(an_account, add_unlocked, 400, 4, all_added, 0, 10, &many));
    BREAKS("inside at once", tt_safe_under_threads(an_account, add_outside_the_limit, 40, 4, all_added, 2, 10, &many));
    BREAKS("never tested", tt_safe_under_threads(an_account, add_unlocked, 4, 4, all_added, 2, 10, &one));
    BREAKS("a deadlock", tt_safe_under_threads(an_account, add_crosswise, 400, 4, all_added, 0, 1, &many));
    BREAKS("at least one item", tt_safe_under_threads(an_account, add_locked, 2, 4, all_added, 0, 1, NULL));

    planted = SOUND;
    HOLDS(tt_linearizable(a_running_store, tt_a_map(&map_calls), 10, NULL));
    HOLDS(tt_linearizable(a_running_store, tt_a_set(&set_calls), 10, NULL));
    HOLDS(tt_linearizable(a_running_store, tt_a_queue(&first_in), 10, NULL));
    planted = UNLOCKED;
    BREAKS("no one-at-a-time", tt_linearizable(a_running_store, tt_a_map(&map_calls), 10, &many));
    BREAKS("no one-at-a-time", tt_linearizable(a_running_store, tt_a_queue(&first_in), 10, &many));
    planted = SOUND;

    const tt_thing a_pool = {new_pool, drop_pool, NULL, NULL}, stuck_pool = {new_pool, wait_forever, NULL, NULL};
    HOLDS(tt_no_starvation(a_pool, submit, 25, 20, 10, NULL));
    BREAKS("no rival ran", tt_no_starvation(a_pool, submit_nothing, 25, 20, 0.2, &one));
    BREAKS("did not return", tt_no_starvation(a_pool, submit_and_wait, 25, 20, 0.2, &one));
    BREAKS("did not return", tt_no_starvation(a_pool, run_it_and_hang, 25, 20, 0.2, &one));
    BREAKS("drop did not return", tt_no_starvation(stuck_pool, submit, 25, 20, 0.2, &one));
    BREAKS("above the backlog", tt_no_starvation(a_pool, submit, 20, 20, 1, NULL));
    rivals_first = true;
    BREAKS("still waiting after 25", tt_no_starvation(a_pool, submit, 25, 20, 10, NULL));

    tt_type counted = tt_int64;
    counted.drop = drop_counted;
    tt_result quick_run = tt_finishes_within(counted, quick, numbers, 5, NULL);
    HOLDS(quick_run);
    expect(dropped == quick_run.ran, __LINE__, "every value is dropped", "");
    dropped = 0;
    tt_result endless = tt_finishes_within(counted, sometimes_endless, numbers, 0.2, &many);
    BREAKS("not finished after 0.2", endless);
    expect(dropped == endless.ran - 1, __LINE__, "a value still in use is not dropped", "");
}

int main(void) {
    test_one_call();
    test_lists();
    test_steps();
    test_failures();
    test_waste();
    test_threads();
    printf("%d checks, %d failed\n", checks, failures);
    fflush(stdout);
    return failures ? 1 : 0;
}
