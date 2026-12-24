# Test templates

26 rules that many programs share. A template knows only the rule. Your test gives it your function and a generator of
random inputs, and the template checks the rule on many cases, usually 200. A failure names the seed that makes the
same case again.

- `c/` is the base version: C11 and POSIX threads, no other library.
- `python/quality/` has the same 26 for Python 3.11 or later, standard library only. Each file starts with its own guide.

A template finds only what your generator can reach and your check looks at. A pass means that no fault was found.

| Question | Template | Rule |
|---|---|---|
| Is the result right? | `postcondition` | The result passes a check that is easier than computing it |
| | `matches_reference` | Same result as a slow, simple or old version. Against itself: same input, same result |
| | `metamorphic` | Change the input in a known way, and the result changes in a known way |
| | `bounded` | The result stays between two limits |
| | `monotonic` | More in never gives less out |
| | `nothing_lost` | The result has the same items as the input, each as often |
| | `in_order` | A walk that stops and resumes skips and repeats nothing |
| | `for_all` | Any other rule about one case |
| Does it stay consistent? | `idempotent`, `idempotent_in_place` | Doing it twice is the same as doing it once |
| | `order_independent` | The order of the input does not matter |
| | `round_trip` | Encode, then decode, gives the input back |
| | `undoes` | Undo puts back what do changed |
| | `equivalence_relation` | "The same as" works both ways and in chains |
| Does it work through many steps? | `stateful` | Random steps on the real thing and on a simple model give the same results |
| | `behaves_like` | The same, with the model ready: a set, a map, a queue or a counter |
| What if something goes wrong? | `never_crashes` | Strange input is handled |
| | `survives_faults` | A save that is killed, meets a full disk or meets a file held open keeps the old or the new data |
| | `spares_the_rest` | One failed item does not stop the others |
| Does it waste anything? | `resources_returned` | What was taken is given back |
| | `no_leak` | Memory does not grow with each use |
| | `calls_at_most` | An expensive call is not repeated |
| Many threads at once | `safe_under_threads` | No lost update, no deadlock, never more inside than allowed |
| | `linearizable` | Calls made at once give results that some one-at-a-time order gives too |
| | `no_starvation` | Whoever waits gets a turn |
| | `finishes_within` | It ends in time |

## C

The names start with `tt_`. `c/templates.h` describes every call.

```c
#include "templates.h"
#include <stdio.h>

/* the code under test */
static int64_t clamp(int64_t x) { return x < 0 ? 0 : x > 100 ? 100 : x; }

/* what the template needs to know about it */
static void f(void *in, void *out) { *(int64_t *)out = clamp(*(int64_t *)in); }
static bool numbers(tt_random *rng, void *out) { return *(int64_t *)out = tt_between(rng, -1000, 1000), true; }

int main(void) {
    tt_result r = tt_idempotent(tt_int64, f, numbers, NULL);
    puts(r.ok ? "ok" : r.message);
    return !r.ok;
}
```

Build the library once, then link your test with it. From the folder `c`:

```sh
gcc -std=gnu11 -O1 -c rules.c steps.c failures.c threads.c
gcc -std=gnu11 -I. my_test.c rules.o steps.o failures.o threads.o -o my_test -pthread
```

Some templates must see inside the code under test. Compile that code, and only that code, with one more option:

| Template | Option | Without it |
|---|---|---|
| `survives_faults`, `no_leak` | `-include hooks.h` | The template fails and says that it saw nothing |
| `safe_under_threads`, `linearizable` | `-fsanitize-coverage=trace-pc` | It works, but finds fewer races |

Limits:
- `hooks.h` sees `fopen`, `fprintf`, `rename`, `malloc` and the like. It does not see `open`, `write`, `MoveFileEx` or
  C++ streams and `new`.
- `never_crashes` stops at a wrong memory access. To find reads just past the end of a buffer, build with
  AddressSanitizer too. For races, ThreadSanitizer finds what no run happened to hit.
- `behaves_like` uses any numbers as keys and values, and amounts from 1 to 2^40 for a counter. If your thing takes less, narrow them:
  `tt_textbook book = tt_a_map(&calls); book.keys = (tt_range){1, 1000};`
- `survives_faults` cannot test a save that keeps its file open between calls.
- A call that never ends is left behind on its thread. It ends with the program.

Other languages can use the C version if they can call C and pass C a function, such as Rust, Go, C# or C++. Values are
plain blocks of memory. The code under test in such a language is not seen by the two options above. This has not been
tried yet, except that `templates.h` compiles as C++.

Test the templates themselves, from the folder `c`. Each one must accept correct code and catch a planted bug:

```sh
gcc -std=gnu11 -O1 -c rules.c steps.c failures.c threads.c
gcc -std=gnu11 -include hooks.h -fsanitize-coverage=trace-pc -c test_templates.c
gcc test_templates.o rules.o steps.o failures.o threads.o -o test_templates -pthread -lm
./test_templates
```

Tested with GCC 15 on Windows only.

## Python

Put the folder `python` on the import path.

```python
from quality import properties as P

def test_clamp_twice_is_clamp_once():
    P.idempotent(lambda x: max(0, min(x, 100)), lambda rng: rng.randint(-1000, 1000))
```

The tests of the Python version are in the [DiscordBot](https://github.com/ErChoi-com/DiscordBot) repo, where it is used.
