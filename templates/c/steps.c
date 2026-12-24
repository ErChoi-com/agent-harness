/* Templates over many steps: the real thing against a simple model. */
#include "internal.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    tt_thing real, model;
    const tt_step *steps;
    int count;
    tt_check agree;
    tt_range keys, values;
    bool stepped;
} machine;

static void note(char *history, size_t room, const tt_step *step, const void *argument) {
    char text[60] = "";
    size_t used = strlen(history);
    if (step->argument.size) tt_show(step->argument, argument, text, sizeof text);
    snprintf(history + used, room - used, "%s%s(%s)", used ? " " : "", step->name, text);
}

static bool run_history(void *value, void *context, uint64_t seed, char *why) {
    machine *m = context;
    (void)seed;
    tt_random rng = tt_seeded((uint64_t) * (int64_t *)value);
    rng.keys = m->keys;
    rng.values = m->values;
    void *real = m->real.make(), *model = m->model.make();
    int length = (int)tt_between(&rng, 1, TT_MAX_STEPS);
    char history[160] = "";   /* the end of a long one is cut off; the seed repeats it */
    bool ok = true;
    for (int i = 0; ok && i < length; i++) {
        int choice = (int)tt_between(&rng, 0, m->count - (m->real.reopen ? 0 : 1));
        if (choice == m->count) {
            size_t used = strlen(history);
            snprintf(history + used, sizeof history - used, " reopen");
            real = m->real.reopen(real);
            if (!real) return tt_fail(why, "reopen gave nothing; steps:%s", history);
        } else {
            const tt_step *step = &m->steps[choice];
            void *argument = tt_new(step->argument.size), *own = NULL;
            void *got = tt_new(step->result.size), *want = tt_new(step->result.size);
            if (!step->generate || step->generate(&rng, argument)) {
                m->stepped = true;
                note(history, sizeof history, step, argument);
                own = tt_twin(argument, step->argument.size);
                step->real(real, own, got, step->context);
                step->model(model, argument, want, step->context);
                if (step->result.size && !tt_equal(step->result, got, want)) {
                    char a[30], b[30];
                    ok = tt_fail(why, "%s gave %s, the model %s; steps: %s", step->name,
                                 tt_show(step->result, got, a, sizeof a), tt_show(step->result, want, b, sizeof b),
                                 history);
                }
            }
            free(argument);
            free(own);
            free(got);
            free(want);
        }
        if (ok && m->agree) {
            char reason[TT_WHY] = "";
            if (!m->agree(real, model, reason))
                ok = tt_fail(why, "real and model disagree %.60s; steps: %s", reason, history);
        }
    }
    if (m->real.drop) m->real.drop(real);
    if (m->model.drop) m->model.drop(model);
    return ok;
}

static tt_result run_machine(const char *name, machine *m, const tt_options *options) {
    bool compared = m->agree != NULL;
    for (int i = 0; i < m->count; i++) compared = compared || m->steps[i].result.size;
    if (!compared) return tt_refuse(name, "no step has a result and there is no agree, so nothing would be tested");
    tt_result result = tt_run(name, tt_int64, tt_make_seed, run_history, m, options);
    if (result.ok && !m->stepped) return tt_refuse(name, "every step was skipped, so nothing was tested");
    return result;
}

tt_result tt_stateful(tt_thing real, tt_thing model, const tt_step *steps, int step_count, tt_check agree,
                      const tt_options *options) {
    machine m = {.real = real, .model = model, .steps = steps, .count = step_count, .agree = agree};
    return run_machine("stateful", &m, options);
}

tt_result tt_behaves_like(tt_thing real, tt_textbook textbook, const tt_options *options) {
    machine m = {.real = real, .model = textbook.model, .steps = textbook.steps, .count = textbook.step_count,
                 .keys = textbook.keys, .values = textbook.values};
    char name[60];
    snprintf(name, sizeof name, "behaves_like(%s)", textbook.name);
    return run_machine(name, &m, options);
}

/* ---- the textbook types: one list of numbers serves as the model of all ---- */

enum { MODEL_ROOM = 256 };   /* more than any history here can add */

typedef struct {
    int64_t key, value;
} pair;
typedef struct {
    int count;
    pair items[MODEL_ROOM];
} simple;
typedef struct {
    int64_t present, value;
} answer;

static void *make_simple(void) {
    return tt_new(sizeof(simple));
}
static void *copy_simple(const void *model) {
    return tt_twin(model, sizeof(simple));
}
static const tt_thing simple_model = {make_simple, free, copy_simple, NULL};

static int find(const simple *model, int64_t key) {
    int i = 0;
    while (i < model->count && model->items[i].key != key) i++;
    return i;
}
static void take_out(simple *model, int i) {
    if (i >= model->count) return;
    memmove(&model->items[i], &model->items[i + 1], sizeof(pair) * (size_t)(model->count - i - 1));
    model->count--;
}
static void put_in(simple *model, int64_t key, int64_t value) {
    int i = find(model, key);
    if (i == model->count) model->count++;
    model->items[i] = (pair){key, value};
}

/* Reads mostly use a known key, so they find something. Writes mostly use a new
 * one, so the structure grows and a small limit on its size shows. */
static bool key_to_read(tt_random *rng, void *out) {
    *(int64_t *)out = tt_key_known(rng, 70);
    return true;
}
static bool key_to_remove(tt_random *rng, void *out) {
    *(int64_t *)out = tt_key_known(rng, 30);
    return true;
}
static bool key_to_write(tt_random *rng, void *out) {
    *(int64_t *)out = tt_key_known(rng, 10);
    return true;
}
static bool pair_to_write(tt_random *rng, void *out) {
    *(pair *)out = (pair){tt_key_known(rng, 10), tt_edgy(rng, rng->values)};
    return true;
}
static void show_pair(const void *value, char *text, size_t room) {
    const pair *p = value;
    snprintf(text, room, "%" PRId64 ", %" PRId64, p->key, p->value);
}
static void show_answer(const void *value, char *text, size_t room) {
    const answer *a = value;
    if (a->present) snprintf(text, room, "%" PRId64, a->value);
    else snprintf(text, room, "nothing");
}
static const tt_type pair_type = {sizeof(pair), NULL, show_pair, NULL};
static const tt_type answer_type = {sizeof(answer), NULL, show_answer, NULL};
static const tt_type none = {0, NULL, NULL, NULL};

static void add_step(tt_textbook *book, tt_step step) {
    book->steps[book->step_count++] = step;
}
static void model_remove(void *model, void *argument, void *result, const void *calls) {
    (void)result, (void)calls;
    take_out(model, find(model, *(int64_t *)argument));
}
static void model_size(void *model, void *argument, void *result, const void *calls) {
    (void)argument, (void)calls;
    *(int64_t *)result = ((simple *)model)->count;
}
static void model_get(void *model, void *argument, void *result, const void *calls) {
    (void)calls;
    simple *m = model;
    int i = find(m, *(int64_t *)argument);
    if (i < m->count) *(answer *)result = (answer){1, m->items[i].value};
}

/* set */
static void set_add(void *set, void *argument, void *result, const void *calls) {
    (void)result;
    ((const tt_set_calls *)calls)->add(set, *(int64_t *)argument);
}
static void set_remove(void *set, void *argument, void *result, const void *calls) {
    (void)result;
    ((const tt_set_calls *)calls)->remove(set, *(int64_t *)argument);
}
static void set_contains(void *set, void *argument, void *result, const void *calls) {
    *(int64_t *)result = ((const tt_set_calls *)calls)->contains(set, *(int64_t *)argument);
}
static void set_size(void *set, void *argument, void *result, const void *calls) {
    (void)argument;
    *(int64_t *)result = ((const tt_set_calls *)calls)->size(set);
}
static void model_add(void *model, void *argument, void *result, const void *calls) {
    (void)result, (void)calls;
    put_in(model, *(int64_t *)argument, 1);
}
static void model_contains(void *model, void *argument, void *result, const void *calls) {
    (void)calls;
    *(int64_t *)result = find(model, *(int64_t *)argument) < ((simple *)model)->count;
}
tt_textbook tt_a_set(const tt_set_calls *calls) {
    tt_textbook book = {.name = "set", .model = simple_model};
    add_step(&book, (tt_step){"add", tt_int64, key_to_write, none, set_add, model_add, calls});
    add_step(&book, (tt_step){"remove", tt_int64, key_to_remove, none, set_remove, model_remove, calls});
    add_step(&book, (tt_step){"contains", tt_int64, key_to_read, tt_int64, set_contains, model_contains, calls});
    if (calls->size) add_step(&book, (tt_step){"size", none, NULL, tt_int64, set_size, model_size, calls});
    return book;
}

/* map */
static void map_put(void *map, void *argument, void *result, const void *calls) {
    (void)result;
    pair *p = argument;
    ((const tt_map_calls *)calls)->put(map, p->key, p->value);
}
static void map_get(void *map, void *argument, void *result, const void *calls) {
    int64_t value = 0;
    if (((const tt_map_calls *)calls)->get(map, *(int64_t *)argument, &value)) *(answer *)result = (answer){1, value};
}
static void map_remove(void *map, void *argument, void *result, const void *calls) {
    (void)result;
    ((const tt_map_calls *)calls)->remove(map, *(int64_t *)argument);
}
static void map_size(void *map, void *argument, void *result, const void *calls) {
    (void)argument;
    *(int64_t *)result = ((const tt_map_calls *)calls)->size(map);
}
static void model_put(void *model, void *argument, void *result, const void *calls) {
    (void)result, (void)calls;
    pair *p = argument;
    put_in(model, p->key, p->value);
}
tt_textbook tt_a_map(const tt_map_calls *calls) {
    tt_textbook book = {.name = "map", .model = simple_model};
    add_step(&book, (tt_step){"put", pair_type, pair_to_write, none, map_put, model_put, calls});
    add_step(&book, (tt_step){"get", tt_int64, key_to_read, answer_type, map_get, model_get, calls});
    if (calls->remove) add_step(&book, (tt_step){"remove", tt_int64, key_to_remove, none, map_remove, model_remove, calls});
    if (calls->size) add_step(&book, (tt_step){"size", none, NULL, tt_int64, map_size, model_size, calls});
    return book;
}

/* queue */
static void queue_push(void *queue, void *argument, void *result, const void *calls) {
    (void)result;
    ((const tt_queue_calls *)calls)->push(queue, *(int64_t *)argument);
}
static void queue_pop(void *queue, void *argument, void *result, const void *calls) {
    (void)argument;
    int64_t item = 0;
    if (((const tt_queue_calls *)calls)->pop(queue, &item)) *(answer *)result = (answer){1, item};
}
static void queue_size(void *queue, void *argument, void *result, const void *calls) {
    (void)argument;
    *(int64_t *)result = ((const tt_queue_calls *)calls)->size(queue);
}
static void model_push(void *model, void *argument, void *result, const void *calls) {
    (void)result, (void)calls;
    simple *m = model;
    m->items[m->count++] = (pair){*(int64_t *)argument, 0};
}
static void model_pop(void *model, void *argument, void *result, const void *calls) {
    (void)argument;
    simple *m = model;
    if (!m->count) return;
    tt_queue_order order = ((const tt_queue_calls *)calls)->order;
    int next = order == TT_LAST_IN_FIRST_OUT ? m->count - 1 : 0;
    if (order == TT_SMALLEST_FIRST)
        for (int i = 1; i < m->count; i++)
            if (m->items[i].key < m->items[next].key) next = i;
    *(answer *)result = (answer){1, m->items[next].key};
    take_out(m, next);
}
tt_textbook tt_a_queue(const tt_queue_calls *calls) {
    tt_textbook book = {.name = "queue", .model = simple_model};
    add_step(&book, (tt_step){"push", tt_int64, key_to_write, none, queue_push, model_push, calls});
    add_step(&book, (tt_step){"pop", none, NULL, answer_type, queue_pop, model_pop, calls});
    if (calls->size) add_step(&book, (tt_step){"size", none, NULL, tt_int64, queue_size, model_size, calls});
    return book;
}

/* counter; adding to a known key is the point of it, so that happens half the time */
static bool amount_to_add(tt_random *rng, void *out) {
    *(pair *)out = (pair){tt_key(rng), tt_edgy(rng, rng->values)};
    return true;
}
static void counter_add(void *counter, void *argument, void *result, const void *calls) {
    (void)result;
    pair *p = argument;
    ((const tt_counter_calls *)calls)->add(counter, p->key, p->value);
}
static void counter_get(void *counter, void *argument, void *result, const void *calls) {
    *(int64_t *)result = ((const tt_counter_calls *)calls)->get(counter, *(int64_t *)argument);
}
static void counter_reset(void *counter, void *argument, void *result, const void *calls) {
    (void)result;
    ((const tt_counter_calls *)calls)->reset(counter, *(int64_t *)argument);
}
static void model_count(void *model, void *argument, void *result, const void *calls) {
    (void)result, (void)calls;
    simple *m = model;
    pair *p = argument;
    int i = find(m, p->key);
    put_in(m, p->key, p->value + (i < m->count ? m->items[i].value : 0));
}
static void model_total(void *model, void *argument, void *result, const void *calls) {
    answer found = {0, 0};
    model_get(model, argument, &found, calls);
    *(int64_t *)result = found.value;
}
tt_textbook tt_a_counter(const tt_counter_calls *calls) {
    tt_textbook book = {.name = "counter", .model = simple_model, .values = {1, INT64_C(1) << 40}};
    add_step(&book, (tt_step){"add", pair_type, amount_to_add, none, counter_add, model_count, calls});
    add_step(&book, (tt_step){"get", tt_int64, key_to_read, tt_int64, counter_get, model_total, calls});
    if (calls->reset)
        add_step(&book, (tt_step){"reset", tt_int64, key_to_remove, none, counter_reset, model_remove, calls});
    return book;
}
