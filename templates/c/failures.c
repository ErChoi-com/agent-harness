/* Templates about faults and waste, and the functions behind hooks.h. */
#define TT_NO_MACROS
#include "hooks.h"
#include "internal.h"

#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <process.h>
#define make_folder(path) _mkdir(path)
#define remove_folder(path) _rmdir(path)
#define process_number() _getpid()
#define set_size(file, size) _chsize(_fileno(file), size)
#else
#include <unistd.h>
#define make_folder(path) mkdir(path, 0700)
#define remove_folder(path) rmdir(path)
#define process_number() getpid()
#define set_size(file, size) ftruncate(fileno(file), size)
#endif

/* ---- files: a disk that fails at a chosen step ---------------------------- */

enum { PATH_ROOM = 512, OPEN_FILES = 16 };
typedef enum { NO_FAULT, KILLED, DISK_FULL, FILE_BUSY, FAULTS } fault;
static const char *const fault_names[] = {"no fault", "the process killed", "the disk full", "the file held open"};
typedef enum { OPENING, READING, WRITING, CLOSING, MOVING } action;

/* A file open for writing. What was written since the last flush is only in
 * memory, so a kill or a full disk can still lose it. */
typedef struct {
    FILE *file;
    long flushed;   /* size at the last flush */
    bool dirty, failed;
} open_file;

/* A killed save is not left with a jump: its locks would stay locked. Instead
 * the disk is dead from then on: every call fails and changes nothing. */
static struct {
    bool on, dead;
    char folder[PATH_ROOM];
    fault kind;
    int at, steps, changes;
    open_file files[OPEN_FILES];
} disk;   /* one save at a time, on one thread */

static bool in_folder(const char *path) {
    return disk.on && strncmp(path, disk.folder, strlen(disk.folder)) == 0;
}

static open_file *tracked(FILE *file) {
    for (int i = 0; disk.on && i < OPEN_FILES; i++)
        if (disk.files[i].file == file) return &disk.files[i];
    return NULL;
}

static long size_of(FILE *file) {
    long place = ftell(file);
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    fseek(file, place, SEEK_SET);
    return size;
}

/* Close a file and keep only half of what was added since the last flush. */
static void cut(open_file *f) {
    if (f->dirty) {
        fflush(f->file);
        long size = size_of(f->file);
        if (size > f->flushed && set_size(f->file, f->flushed + (size - f->flushed) / 2) != 0)
            tt_stop("cannot shorten a file");
    }
    fclose(f->file);
    f->file = NULL;
}

static void close_all(void) {
    for (int i = 0; i < OPEN_FILES; i++)
        if (disk.files[i].file) cut(&disk.files[i]);
}

/* Counts a step; true when it must fail, with errno set. */
static bool step_fails(action what) {
    if (disk.dead) {
        errno = EIO;
        return true;
    }
    disk.steps++;
    disk.changes += what != READING;
    if (disk.kind == NO_FAULT || disk.steps < disk.at) return false;
    if (disk.kind == KILLED) {
        disk.dead = true;
        errno = EIO;
        return true;
    }
    if (disk.kind == DISK_FULL && (what == WRITING || what == CLOSING)) {
        errno = ENOSPC;
        return true;
    }
    if (disk.kind == FILE_BUSY && disk.steps == disk.at && what != WRITING && what != CLOSING) {
        errno = EACCES;
        return true;
    }
    return false;
}

FILE *tt_fopen(const char *path, const char *mode) {
    if (!in_folder(path)) return fopen(path, mode);
    bool writes = strpbrk(mode, "wa+") != NULL;
    if (!writes) {
        FILE *there = fopen(path, mode);
        if (!there) return NULL;   /* nothing to read is no step */
        fclose(there);
        return step_fails(READING) ? NULL : fopen(path, mode);
    }
    /* A process killed here has already emptied the file. */
    bool dies = !disk.dead && disk.kind == KILLED && disk.steps + 1 >= disk.at;
    if (dies) {
        FILE *opened = fopen(path, mode);
        if (opened) fclose(opened);
    }
    if (step_fails(OPENING)) return NULL;
    FILE *file = fopen(path, mode);
    if (!file) return NULL;
    for (int i = 0; i < OPEN_FILES; i++)
        if (!disk.files[i].file) {
            open_file *f = &disk.files[i];
            f->file = file;
            f->dirty = f->failed = false;
            f->flushed = size_of(file);
            return file;
        }
    tt_stop("more than 16 files open in one save");
    return NULL;
}

size_t tt_fwrite(const void *data, size_t size, size_t count, FILE *file) {
    open_file *f = tracked(file);
    if (!f || !size || !count) return fwrite(data, size, count, file);
    f->dirty = true;
    /* Killed or full: half of it still arrives. */
    bool stops = !disk.dead && disk.kind != NO_FAULT && disk.kind != FILE_BUSY && disk.steps + 1 >= disk.at;
    if (stops) fwrite(data, 1, size * count / 2, file);
    if (step_fails(WRITING)) {
        f->failed = true;
        return count / 2;
    }
    return fwrite(data, size, count, file);
}
int tt_fputs(const char *text, FILE *file) {
    size_t length = strlen(text);
    return tt_fwrite(text, 1, length, file) == length ? 1 : EOF;
}
int tt_fputc(int c, FILE *file) {
    unsigned char byte = (unsigned char)c;
    if (!tracked(file)) return fputc(c, file);
    return tt_fwrite(&byte, 1, 1, file) == 1 ? byte : EOF;
}
int tt_vfprintf(FILE *file, const char *format, va_list values) {
    if (!tracked(file)) return vfprintf(file, format, values);
    va_list again;
    va_copy(again, values);
    int length = vsnprintf(NULL, 0, format, values);
    char *text = length < 0 ? NULL : tt_new((size_t)length + 1);
    if (text) vsnprintf(text, (size_t)length + 1, format, again);
    va_end(again);
    if (!text) return -1;
    bool written = tt_fwrite(text, 1, (size_t)length, file) == (size_t)length;
    free(text);
    return written ? length : -1;
}
int tt_fprintf(FILE *file, const char *format, ...) {
    va_list values;
    va_start(values, format);
    int written = tt_vfprintf(file, format, values);
    va_end(values);
    return written;
}
int tt_fflush(FILE *file) {
    int all = 0;
    for (int i = 0; !file && disk.on && i < OPEN_FILES; i++)   /* fflush(NULL) flushes every file */
        if (disk.files[i].file && tt_fflush(disk.files[i].file)) all = EOF;
    open_file *f = file ? tracked(file) : NULL;
    if (!f || !f->dirty) return fflush(file) ? EOF : all;
    if (step_fails(CLOSING)) {
        f->failed = true;
        return EOF;
    }
    int result = fflush(file);
    if (result == 0) {
        f->dirty = false;
        f->flushed = size_of(file);
    }
    return result;
}
int tt_fclose(FILE *file) {
    open_file *f = tracked(file);
    if (!f) return fclose(file);
    if ((f->dirty || disk.dead) && step_fails(CLOSING)) {   /* the file is closed all the same, without the rest */
        int reason = errno;
        cut(f);
        errno = reason;
        return EOF;
    }
    f->file = NULL;
    return fclose(file);
}
int tt_ferror(FILE *file) {
    open_file *f = tracked(file);
    return (f && f->failed) || ferror(file);
}
void tt_clearerr(FILE *file) {
    open_file *f = tracked(file);
    if (f) f->failed = false;
    clearerr(file);
}
int tt_rename(const char *from, const char *to) {
    if ((in_folder(from) || in_folder(to)) && step_fails(MOVING)) return -1;
    return rename(from, to);
}
int tt_remove(const char *path) {
    if (in_folder(path) && step_fails(MOVING)) return -1;
    return remove(path);
}

/* ---- survives_faults ------------------------------------------------------ */

typedef struct {
    tt_type value;
    bool (*save)(const char *folder, const void *value);
    bool (*load)(const char *folder, void *value);
    tt_generate pairs;
    bool silent;
} saving;

typedef struct {
    bool saved;       /* what save() returned */
    int steps, changes;
} attempt_end;

static void empty_folder(const char *folder) {
    DIR *entries = opendir(folder);
    if (!entries) return;
    for (struct dirent *entry; (entry = readdir(entries));) {
        char path[PATH_ROOM * 2];
        snprintf(path, sizeof path, "%s/%s", folder, entry->d_name);
        if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
        if (remove(path) == 0 || remove_folder(path) == 0) continue;   /* a link goes here, not what it points to */
        empty_folder(path);
        remove_folder(path);
    }
    closedir(entries);
}

static attempt_end save_with_fault(const saving *c, const char *folder, const void *value, fault kind, int at) {
    memset(&disk, 0, sizeof disk);
    snprintf(disk.folder, sizeof disk.folder, "%s", folder);
    disk.kind = kind;
    disk.at = at;
    disk.on = true;
    bool saved = c->save(folder, value) && !disk.dead;
    close_all();   /* files the save forgot to close */
    disk.on = false;
    return (attempt_end){saved, disk.steps, disk.changes};
}

static bool try_faults(const saving *c, const char *folder, const char *old, const char *new_, char *why) {
    void *before = tt_new(c->value.size), *after = tt_new(c->value.size), *got = tt_new(c->value.size);
    bool ok = true;
    if (!c->save(folder, old) || !c->load(folder, before)) ok = tt_fail(why, "saving the old value fails without a fault");
    attempt_end clean = {false, 0, 0};
    if (ok) {
        clean = save_with_fault(c, folder, new_, NO_FAULT, 0);
        if (!clean.changes) ok = tt_fail(why, "the save wrote no file that hooks.h sees, so nothing was tested");
        else if (!clean.saved || !c->load(folder, after)) ok = tt_fail(why, "saving over it fails without a fault");
        else if (tt_equal(c->value, before, after)) ok = tt_fail(why, "old and new load the same, so nothing was tested");
    }
    for (fault kind = KILLED; ok && kind < FAULTS; kind++)
        for (int at = 1; ok && at <= clean.steps; at++) {
            empty_folder(folder);
            c->save(folder, old);
            attempt_end end = save_with_fault(c, folder, new_, kind, at);
            memset(got, 0, c->value.size);
            const char *what = NULL;
            if (!c->load(folder, got)) what = "nothing can be loaded";
            else if (!tt_equal(c->value, got, before) && !tt_equal(c->value, got, after))
                what = "it loads neither the old nor the new value";
            else if (!c->silent && end.saved && !tt_equal(c->value, got, after))
                what = "save returned true, but the new value is not there";
            else if (!c->save(folder, new_) || !c->load(folder, got) || !tt_equal(c->value, got, after))
                what = "saving again no longer works";
            if (what) ok = tt_fail(why, "with %s at step %d of %d, %s", fault_names[kind], at, clean.steps, what);
        }
    free(before);
    free(after);
    free(got);
    return ok;
}

static bool make_pair(tt_random *rng, void *out, void *context) {
    return ((saving *)context)->pairs(rng, out);
}
static bool run_faults(void *pair, void *context, uint64_t seed, char *why) {
    saving *c = context;
    static int folders;
    const char *base = getenv("TMPDIR");
    if (!base) base = getenv("TEMP");
#ifndef _WIN32
    if (!base) base = "/tmp";
#endif
    char folder[PATH_ROOM];
    (void)seed;
    snprintf(folder, sizeof folder, "%s/tt-%d-%ld-%d", base ? base : ".", (int)process_number(), (long)time(NULL),
             folders++);
    if (make_folder(folder) != 0) return tt_fail(why, "cannot make the folder %.180s", folder);
    bool ok = try_faults(c, folder, pair, (const char *)pair + c->value.size, why);
    empty_folder(folder);
    remove_folder(folder);
    return ok;
}
tt_result tt_survives_faults(tt_type value, bool (*save)(const char *folder, const void *value),
                             bool (*load)(const char *folder, void *value), tt_generate pairs, bool silent,
                             const tt_options *options) {
    saving c = {value, save, load, pairs, silent};
    tt_options fewer = options ? *options : (tt_options){0, 0, 0};
    if (!fewer.seeds) fewer.seeds = 10;   /* each one saves some dozens of times */
    return tt_run("survives_faults", (tt_type){value.size * 2, NULL, NULL, NULL}, make_pair, run_faults, &c, &fewer);
}

/* ---- memory ---------------------------------------------------------------- */

/* A table on the side, so that memory from elsewhere can still be freed here. */
typedef struct block {
    struct block *next;
    void *memory;
    size_t size;
} block;
enum { BUCKETS = 4096 };
static struct {
    pthread_mutex_t lock;
    block *buckets[BUCKETS];
    int64_t bytes, blocks_made;
} memory = {.lock = PTHREAD_MUTEX_INITIALIZER};

static block **bucket_of(const void *pointer) {
    uintptr_t n = (uintptr_t)pointer;
    return &memory.buckets[(n >> 4 ^ n >> 16) % BUCKETS];
}
static void *remember(void *pointer, size_t size) {
    if (!pointer) return NULL;
    block *b = tt_new(sizeof *b);
    pthread_mutex_lock(&memory.lock);
    block **bucket = bucket_of(pointer);
    *b = (block){*bucket, pointer, size};
    *bucket = b;
    memory.bytes += (int64_t)size;
    memory.blocks_made++;
    pthread_mutex_unlock(&memory.lock);
    return pointer;
}
static void forget(const void *pointer) {
    pthread_mutex_lock(&memory.lock);
    block **at = bucket_of(pointer);
    while (*at && (*at)->memory != pointer) at = &(*at)->next;
    block *found = *at;
    if (found) {
        *at = found->next;
        memory.bytes -= (int64_t)found->size;
    }
    pthread_mutex_unlock(&memory.lock);
    free(found);
}

void *tt_malloc(size_t size) {
    return remember(malloc(size), size);
}
void *tt_calloc(size_t count, size_t size) {
    return remember(calloc(count, size), count * size);
}
void *tt_realloc(void *old, size_t size) {
    /* Forgotten first: once realloc has freed it, another thread may get the same address. */
    size_t before = 0;
    bool known = false;
    pthread_mutex_lock(&memory.lock);
    for (block *b = old ? *bucket_of(old) : NULL; b; b = b->next)
        if (b->memory == old) {
            known = true;
            before = b->size;
        }
    pthread_mutex_unlock(&memory.lock);
    if (known) forget(old);
    void *grown = realloc(old, size);
    if (grown) return remember(grown, size);
    if (known && size) remember(old, before);   /* it failed, so the old block is still there */
    return NULL;
}
char *tt_strdup(const char *text) {
    size_t size = strlen(text) + 1;
    char *copy = tt_malloc(size);
    return copy ? memcpy(copy, text, size) : NULL;
}
void tt_free(void *pointer) {
    if (pointer) forget(pointer);
    free(pointer);
}

typedef struct {
    tt_type in;
    void (*use)(void *x);
    tt_generate cases;
    double allow;
    int64_t used;
} leaking;

static int use_many(leaking *c, tt_random *rng) {
    int used = 0;
    for (int i = 0; i < 200; i++) {
        void *x = tt_new(c->in.size);
        if (c->cases(rng, x)) {
            c->use(x);
            used++;
            if (c->in.drop) c->in.drop(x);
        }
        free(x);
    }
    c->used += used;
    return used;
}
static bool run_no_leak(void *value, void *context, uint64_t seed, char *why) {
    leaking *c = context;
    (void)seed;
    tt_random rng = tt_seeded((uint64_t) * (int64_t *)value);
    use_many(c, &rng);   /* fills the caches */
    double least = -1;
    for (int round = 0; round < 4; round++) {   /* a leak grows every time, a late allocation only once */
        int64_t before = memory.bytes;
        int used = use_many(c, &rng);
        double kept = used ? (double)(memory.bytes - before) / used : 0;
        if (round == 0 || kept < least) least = kept;
    }
    return least <= c->allow || tt_fail(why, "each use keeps about %.1f bytes, at most %.1f allowed", least, c->allow);
}
tt_result tt_no_leak(tt_type in, void (*use)(void *x), tt_generate cases, double allow, const tt_options *options) {
    leaking c = {in, use, cases, allow, 0};
    int64_t before = memory.blocks_made;
    tt_options fewer = options ? *options : (tt_options){0, 0, 0};
    if (!fewer.seeds) fewer.seeds = 5;
    tt_result result = tt_run("no_leak", tt_int64, tt_make_seed, run_no_leak, &c, &fewer);
    if (result.ok && !c.used) return tt_refuse("no_leak", "every case was skipped, so nothing was tested");
    if (result.ok && memory.blocks_made == before)
        return tt_refuse("no_leak", "hooks.h saw no memory allocated, so nothing was tested");
    return result;
}

/* ---- calls_at_most --------------------------------------------------------- */

typedef struct call {
    struct call *next;
    size_t size;
    int times;
    unsigned char argument[];
} call;
static struct {
    pthread_mutex_t lock;
    call *first;
} calls = {.lock = PTHREAD_MUTEX_INITIALIZER};

void tt_called(const void *argument, size_t size) {
    pthread_mutex_lock(&calls.lock);
    call *c = calls.first;
    while (c && (c->size != size || memcmp(c->argument, argument, size))) c = c->next;
    if (!c) {
        c = tt_new(sizeof *c + size);
        c->size = size;
        memcpy(c->argument, argument, size);
        c->next = calls.first;
        calls.first = c;
    }
    c->times++;
    pthread_mutex_unlock(&calls.lock);
}

static void forget_calls(void) {
    while (calls.first) {
        call *one = calls.first;
        calls.first = one->next;
        free(one);
    }
}

typedef struct {
    void (*use)(void *x);
    tt_generate cases;
    int times, total;
} calling;

static bool make_calls(tt_random *rng, void *out, void *context) {
    return ((calling *)context)->cases(rng, out);
}
static bool run_calls(void *x, void *context, uint64_t seed, char *why) {
    calling *c = context;
    (void)seed;
    bool ok = true;
    forget_calls();   /* those that another template made */
    c->use(x);
    while (calls.first) {
        call *one = calls.first;
        c->total += one->times;
        if (ok && one->times > c->times) {
            char text[90];
            tt_type bytes = {one->size, NULL, NULL, NULL};
            ok = tt_fail(why, "called %d times, at most %d allowed, with the bytes %s", one->times, c->times,
                         tt_show(bytes, one->argument, text, sizeof text));
        }
        calls.first = one->next;
        free(one);
    }
    return ok;
}
tt_result tt_calls_at_most(tt_type in, void (*use)(void *x), tt_generate cases, int times, const tt_options *options) {
    calling c = {use, cases, times, 0};
    tt_result result = tt_run("calls_at_most", in, make_calls, run_calls, &c, options);
    if (result.ok && !c.total) return tt_refuse("calls_at_most", "tt_called was never called, so nothing was tested");
    return result;
}

/* ---- spares_the_rest ------------------------------------------------------- */

enum { MOST_ITEMS = 24 };
static bool item_fails[MOST_ITEMS];

static bool planted_work(int item, int64_t *result) {
    if (item < 0 || item >= MOST_ITEMS || item_fails[item]) return false;
    *result = item * 7 + 1;
    return true;
}
static bool run_spares(void *value, void *context, uint64_t seed, char *why) {
    void (*run)(bool (*)(int, int64_t *), int, bool *, int64_t *) = *(void (**)(bool (*)(int, int64_t *), int, bool *,
                                                                                int64_t *))context;
    (void)seed;
    tt_random rng = tt_seeded((uint64_t) * (int64_t *)value);
    int count = (int)tt_between(&rng, 1, MOST_ITEMS), odds = (int)tt_between(&rng, 1, 4);
    bool done[MOST_ITEMS] = {false};
    int64_t results[MOST_ITEMS] = {0};
    for (int i = 0; i < MOST_ITEMS; i++) item_fails[i] = tt_between(&rng, 0, 4) < odds;
    run(planted_work, count, done, results);
    for (int i = 0; i < count; i++) {
        if (item_fails[i] && done[i]) return tt_fail(why, "item %d of %d failed, but counts as done", i, count);
        if (!item_fails[i] && !done[i]) return tt_fail(why, "item %d of %d is lost, though it did not fail", i, count);
        if (done[i] && results[i] != i * 7 + 1) return tt_fail(why, "item %d of %d has a wrong result", i, count);
    }
    return true;
}
tt_result tt_spares_the_rest(void (*run)(bool (*work)(int item, int64_t *result), int count, bool *done,
                                         int64_t *results),
                             const tt_options *options) {
    return tt_run("spares_the_rest", tt_int64, tt_make_seed, run_spares, &run, options);
}
