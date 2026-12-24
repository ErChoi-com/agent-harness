/* Templates for many threads at once and for time. */
#include "internal.h"

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---- pauses ----------------------------------------------------------------- */

static atomic_bool pausing;
static atomic_uint_fast64_t pause_seed;

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);   /* the clock that pthread_cond_timedwait uses */
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}
static void linger(double seconds) {
    for (double end = now() + seconds; now() < end;) sched_yield();
}
static void nap(void) {
    struct timespec moment = {0, 1000000};
    nanosleep(&moment, NULL);
}

void tt_pause(void) {
    static _Thread_local tt_random rng;
    static _Thread_local bool seeded;
    if (!atomic_load_explicit(&pausing, memory_order_relaxed)) return;
    if (!seeded) {
        rng = tt_seeded(atomic_fetch_add(&pause_seed, 1));
        seeded = true;
    }
    if (tt_next(&rng) % 16 == 0) linger(2e-6);
}
/* What `-fsanitize-coverage=trace-pc` calls in every branch of the code under test. */
void __sanitizer_cov_trace_pc(void);
void __sanitizer_cov_trace_pc(void) {
    tt_pause();
}

/* ---- a group of threads with a time limit ------------------------------------ */

typedef struct {
    pthread_mutex_t lock;
    pthread_cond_t ended;
    atomic_int waiting;   /* for all to be there, so that they start together */
    int running;
    void (*body)(void *context, int index);
    void *context;
} team;
typedef struct {
    team *team;
    int index;
} member;

static void *run_member(void *argument) {
    member own = *(member *)argument;
    free(argument);
    team *t = own.team;
    atomic_fetch_sub(&t->waiting, 1);
    while (atomic_load(&t->waiting) > 0) sched_yield();
    t->body(t->context, own.index);
    pthread_mutex_lock(&t->lock);
    t->running--;
    pthread_cond_signal(&t->ended);
    pthread_mutex_unlock(&t->lock);
    return NULL;
}

/* Runs body(context, 0 .. count-1), each on its own thread. Returns how many had not ended after `seconds`;
 * those are left behind, and so is all they use. */
static int run_team(void (*body)(void *context, int index), void *context, int count, double seconds) {
    team *t = tt_new(sizeof *t);
    pthread_t threads[64];
    pthread_mutex_init(&t->lock, NULL);
    pthread_cond_init(&t->ended, NULL);
    atomic_init(&t->waiting, count);
    t->running = count;
    t->body = body;
    t->context = context;
    for (int i = 0; i < count; i++) {
        member *m = tt_new(sizeof *m);
        *m = (member){t, i};
        if (pthread_create(&threads[i], NULL, run_member, m) != 0)
            tt_stop("cannot start a thread");
    }
    double end = now() + seconds;
    struct timespec limit = {(time_t)end, (long)((end - (double)(time_t)end) * 1e9)};
    pthread_mutex_lock(&t->lock);
    while (t->running && pthread_cond_timedwait(&t->ended, &t->lock, &limit) != ETIMEDOUT) continue;
    int left = t->running;
    pthread_mutex_unlock(&t->lock);
    for (int i = 0; i < count; i++) left ? pthread_detach(threads[i]) : pthread_join(threads[i], NULL);
    if (!left) {
        pthread_mutex_destroy(&t->lock);
        pthread_cond_destroy(&t->ended);
        free(t);
    }
    return left;
}

/* ---- finishes_within ---------------------------------------------------------- */

typedef struct {
    tt_type in;
    void (*f)(void *x);
    tt_generate cases;
    double seconds;
} timing;
typedef struct {
    void (*f)(void *x);
    void *x;
} timed_call;

static bool make_timed(tt_random *rng, void *out, void *context) {
    return ((timing *)context)->cases(rng, out);
}
static void call_it(void *context, int index) {
    timed_call *c = context;
    (void)index;
    c->f(c->x);
}
static bool run_timed(void *x, void *context, uint64_t seed, char *why) {
    timing *c = context;
    (void)seed;
    timed_call *one = tt_new(sizeof *one);
    *one = (timed_call){c->f, tt_twin(x, c->in.size)};
    if (run_team(call_it, one, 1, c->seconds)) return tt_fail(why, "not finished after %g seconds", c->seconds);
    if (c->in.drop) c->in.drop(x);
    free(one->x);
    free(one);
    return true;
}
tt_result tt_finishes_within(tt_type in, void (*f)(void *x), tt_generate cases, double seconds,
                             const tt_options *options) {
    timing c = {in, f, cases, seconds};
    tt_options fewer = options ? *options : (tt_options){0, 0, 0};
    if (!fewer.seeds) fewer.seeds = 20;
    in.drop = NULL;   /* run_timed does it, but not under a call that still runs */
    return tt_run("finishes_within", in, make_timed, run_timed, &c, &fewer);
}

/* ---- safe_under_threads --------------------------------------------------------- */

static atomic_int inside, most_inside;

void tt_enter(void) {
    int count = atomic_fetch_add(&inside, 1) + 1, most = atomic_load(&most_inside);
    while (count > most && !atomic_compare_exchange_weak(&most_inside, &most, count)) continue;
    linger(50e-6);   /* long enough for the others to come in, if they can */
}
void tt_leave(void) {
    atomic_fetch_sub(&inside, 1);
}

typedef struct {
    tt_thing thing;
    void (*act)(void *thing, int item);
    int items, threads, at_most;
    tt_check holds;
    double seconds;
} sharing;
typedef struct {
    sharing rules;   /* a copy: a thread left behind may outlive the template */
    void *shared;
} shared_run;

static void act_on_share(void *context, int index) {
    shared_run *run = context;
    for (int i = index; i < run->rules.items; i += run->rules.threads) {
        tt_pause();
        run->rules.act(run->shared, i);
    }
}
static bool run_shared(void *value, void *context, uint64_t seed, char *why) {
    (void)value, (void)seed;
    shared_run *run = tt_new(sizeof *run);
    run->rules = *(sharing *)context;
    run->shared = run->rules.thing.make();
    atomic_store(&inside, 0);
    atomic_store(&most_inside, 0);
    atomic_store(&pausing, true);
    int left = run_team(act_on_share, run, run->rules.threads, run->rules.seconds);
    atomic_store(&pausing, false);
    if (left)
        return tt_fail(why, "%d of %d threads not finished after %g seconds: a deadlock, or too slow", left,
                       run->rules.threads, run->rules.seconds);
    bool ok = true;
    int most = atomic_load(&most_inside), limit = run->rules.at_most;
    if (limit > 0 && !most) ok = tt_fail(why, "no thread called tt_enter, so the limit was never tested");
    else if (limit > 0 && most > limit) ok = tt_fail(why, "%d threads inside at once, at most %d allowed", most, limit);
    else if (!run->rules.holds(run->shared, &run->rules.items, why))
        ok = why[0] ? false : tt_fail(why, "the result is wrong after %d threads", run->rules.threads);
    if (run->rules.thing.drop) run->rules.thing.drop(run->shared);
    free(run);
    return ok;
}
tt_result tt_safe_under_threads(tt_thing thing, void (*act)(void *thing, int item), int items, int threads,
                                tt_check holds, int at_most, double seconds, const tt_options *options) {
    const char *name = "safe_under_threads";
    if (threads < 2 || threads > 64) return tt_refuse(name, "give 2 to 64 threads");
    if (items < threads) return tt_refuse(name, "give at least one item for each thread");
    if (at_most >= threads) return tt_refuse(name, "so few threads cannot exceed the limit; give more");
    sharing c = {thing, act, items, threads, at_most, holds, seconds};
    tt_options fewer = options ? *options : (tt_options){0, 0, 0};
    if (!fewer.seeds) fewer.seeds = 100;
    return tt_run(name, tt_int64, tt_make_seed, run_shared, &c, &fewer);
}

/* ---- linearizable ------------------------------------------------------------------ */

/* Three threads make three calls each. Two calls at the end, one at a time, look at what is left. */
enum { THREADS = 3, EACH = 3, LAST = 2, CALLS = THREADS * EACH + LAST };

typedef struct {
    const tt_step *step;
    void *argument, *result;
    int began, ended;
} timed_step;
typedef struct {
    tt_textbook book;
    void *real;
    timed_step calls[CALLS];
    atomic_int clock;
} at_once;
typedef struct {
    tt_thing real;
    tt_textbook book;
    double seconds;
} linear;

static void make_call(at_once *run, timed_step *call) {
    void *own = tt_twin(call->argument, call->step->argument.size);
    call->began = atomic_fetch_add(&run->clock, 1);
    call->step->real(run->real, own, call->result, call->step->context);
    call->ended = atomic_fetch_add(&run->clock, 1);
    free(own);
}
static void make_calls(void *context, int index) {
    at_once *run = context;
    for (int i = 0; i < EACH; i++) {
        tt_pause();
        make_call(run, &run->calls[index * EACH + i]);
    }
}

/* Whether the calls not in `done` fit some order that starts from `model`. */
static bool some_order(const at_once *run, unsigned done, const void *model) {
    if (done == (1u << CALLS) - 1) return true;
    bool found = false;
    for (int i = 0; !found && i < CALLS; i++) {
        const timed_step *call = &run->calls[i];
        bool next = !(done >> i & 1);
        for (int j = 0; next && j < CALLS; j++)   /* one that ended before this began comes first */
            next = done >> j & 1 || run->calls[j].ended >= call->began;
        if (!next) continue;
        void *state = run->book.model.copy(model), *own = tt_twin(call->argument, call->step->argument.size);
        void *result = tt_new(call->step->result.size);
        call->step->model(state, own, result, call->step->context);
        found = (!call->step->result.size || tt_equal(call->step->result, result, call->result)) &&
                some_order(run, done | 1u << i, state);
        if (run->book.model.drop) run->book.model.drop(state);
        free(own);
        free(result);
    }
    return found;
}
static void describe(const at_once *run, char *why) {
    size_t used = (size_t)snprintf(why, TT_WHY, "no one-at-a-time order fits:");
    for (int i = 0; i < CALLS && used + 1 < TT_WHY; i++) {
        const timed_step *call = &run->calls[i];
        char result[24] = "";
        if (call->step->result.size) tt_show(call->step->result, call->result, result, sizeof result);
        used += (size_t)snprintf(why + used, TT_WHY - used, " [%d-%d]%s%s%s", call->began, call->ended,
                                 call->step->name, result[0] ? "=" : "", result);
    }
}
static bool run_linear(void *value, void *context, uint64_t seed, char *why) {
    linear *c = context;
    (void)seed;
    tt_random rng = tt_seeded((uint64_t) * (int64_t *)value);
    rng.keys = c->book.keys;
    rng.values = c->book.values;
    at_once *run = tt_new(sizeof *run);
    run->book = c->book;   /* the steps are used from here, so the copy must be in place first */
    atomic_init(&run->clock, 0);
    for (int i = 0; i < CALLS; i++) {
        timed_step *call = &run->calls[i];
        bool drawn = false;
        for (int tries = 0; !drawn && tries < 1000; tries++) {
            free(call->argument);
            call->step = &run->book.steps[tt_between(&rng, 0, run->book.step_count - 1)];
            call->argument = tt_new(call->step->argument.size);
            drawn = (i < THREADS * EACH || call->step->result.size) &&
                    (!call->step->generate || call->step->generate(&rng, call->argument));
        }
        if (!drawn) return tt_fail(why, "no step could be drawn in 1000 tries");
        call->result = tt_new(call->step->result.size);
    }
    run->real = c->real.make();
    atomic_store(&pausing, true);
    int left = run_team(make_calls, run, THREADS, c->seconds);
    atomic_store(&pausing, false);
    if (left) return tt_fail(why, "%d of %d threads not finished after %g seconds: a deadlock, or too slow", left,
                             THREADS, c->seconds);
    for (int i = THREADS * EACH; i < CALLS; i++) make_call(run, &run->calls[i]);
    void *model = run->book.model.make();
    bool ok = some_order(run, 0, model);
    if (!ok) describe(run, why);
    if (run->book.model.drop) run->book.model.drop(model);
    if (c->real.drop) c->real.drop(run->real);
    for (int i = 0; i < CALLS; i++) {
        free(run->calls[i].argument);
        free(run->calls[i].result);
    }
    free(run);
    return ok;
}
tt_result tt_linearizable(tt_thing real, tt_textbook textbook, double seconds, const tt_options *options) {
    bool compared = false;
    for (int i = 0; i < textbook.step_count; i++) compared = compared || textbook.steps[i].result.size;
    if (!compared) return tt_refuse("linearizable", "no step has a result, so nothing would be tested");
    if (!textbook.model.copy) return tt_refuse("linearizable", "the model needs a copy");
    linear c = {real, textbook, seconds};
    return tt_run("linearizable", tt_int64, tt_make_seed, run_linear, &c, options);
}

/* ---- no_starvation -------------------------------------------------------------------- */

typedef void (*submitter)(void *thing, bool waiting, void (*task)(void *argument), void *argument);
typedef struct {
    tt_thing thing;
    submitter submit;
    int patience, backlog;
    double seconds;
} fairness;
typedef struct {
    fairness rules;
    void *system;
    atomic_int served;                       /* rivals that ran since the task began to wait */
    atomic_bool begun, asked, over, turn;
} waiting_run;

static void rival_task(void *argument) {
    waiting_run *run = argument;
    atomic_store(&run->begun, true);
    if (atomic_load(&run->asked) && atomic_fetch_add(&run->served, 1) + 1 >= run->rules.patience)
        atomic_store(&run->over, true);
    if (!atomic_load(&run->over)) run->rules.submit(run->system, false, rival_task, run);
}
static void waiting_task(void *argument) {
    waiting_run *run = argument;
    if (!atomic_exchange(&run->over, true)) atomic_store(&run->turn, true);   /* later is too late */
}
static void submit_waiting(void *context, int index) {
    waiting_run *run = context;
    (void)index;
    run->rules.submit(run->system, true, waiting_task, run);
}
static void drop_system(void *context, int index) {
    waiting_run *run = context;
    (void)index;
    run->rules.thing.drop(run->system);
}
static bool wait_for(atomic_bool *flag, double seconds) {
    for (double end = now() + seconds; !atomic_load(flag) && now() < end;) nap();
    return atomic_load(flag);
}
static bool run_waiting(void *value, void *context, uint64_t seed, char *why) {
    (void)value, (void)seed;
    waiting_run *run = tt_new(sizeof *run);
    run->rules = *(fairness *)context;
    run->system = run->rules.thing.make();
    double seconds = run->rules.seconds;
    for (int i = 0; i < run->rules.backlog; i++) run->rules.submit(run->system, false, rival_task, run);
    bool ended = false, begun = wait_for(&run->begun, seconds);
    bool stuck = begun && run_team(submit_waiting, run, 1, seconds);
    if (begun && !stuck) {
        atomic_store(&run->asked, true);
        ended = wait_for(&run->over, seconds);
    }
    atomic_store(&run->over, true);
    bool ok = atomic_load(&run->turn);
    if (!begun) tt_fail(why, "no rival ran in %g seconds", seconds);
    else if (stuck) tt_fail(why, "submit did not return in %g seconds; it must queue the task, not wait for it", seconds);
    else if (ended && !ok) tt_fail(why, "still waiting after %d rivals ran", run->rules.patience);
    else if (!ok) tt_fail(why, "neither the task nor %d rivals ran in %g seconds", run->rules.patience, seconds);
    if (stuck) return false;   /* that thread still uses the system, so both are left behind */
    if (!run_team(drop_system, run, 1, seconds)) free(run);
    else if (ok) ok = tt_fail(why, "drop did not return in %g seconds", seconds);
    return ok;
}
tt_result tt_no_starvation(tt_thing thing, submitter submit, int patience, int backlog, double seconds,
                           const tt_options *options) {
    if (backlog < 1 || patience <= backlog)
        return tt_refuse("no_starvation", "patience must be above the backlog: a fair queue serves those first");
    if (!thing.drop) return tt_refuse("no_starvation", "the thing needs a drop that stops its workers");
    fairness c = {thing, submit, patience, backlog, seconds};
    tt_options fewer = options ? *options : (tt_options){0, 0, 0};
    if (!fewer.seeds) fewer.seeds = 10;
    return tt_run("no_starvation", tt_int64, tt_make_seed, run_waiting, &c, &fewer);
}
