/* cstd's default allocator on a bare-metal machine under QEMU whose board supplies no `sbrk`: linked
 * with `tests/board_probe` but never calling `board_heap_init`, so the board's `sbrk` stays out of
 * the link and cstd's ENOSYS default answers. Every allocation must fail with ENOMEM, and the printf
 * family, which allocates nothing, must still print every conversion, a float's included. */
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

void board_init(void);

static void say(const char *s) {
    size_t n = 0;
    while (s[n]) n++;
    if (write(1, s, n) != (ssize_t)n) {
        /* Nothing can be printed; the exit code still says it. */
    }
}

static int into(char *t, size_t n, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = vsnprintf(t, n, fmt, ap);
    va_end(ap);
    return r;
}

static void never_run(void) { say("FAIL atexit handler ran under quick_exit\n"); }
static void quick_one(void) { say("quick 1\n"); }
static void quick_two(void) { say("quick 2\n"); }

int main(void) {
    board_init();
    int failures = 0;
    errno = 0;
    if (malloc(16) != NULL || errno != ENOMEM) {
        failures++;
        say("FAIL malloc\n");
    }
    errno = 0;
    if (calloc(4, 4) != NULL || errno != ENOMEM) {
        failures++;
        say("FAIL calloc\n");
    }
    errno = 0;
    if (realloc(NULL, 16) != NULL || errno != ENOMEM) {
        failures++;
        say("FAIL realloc\n");
    }
    char text[16];
    errno = 0;
    if (into(text, sizeof text, "%.2f", 1.5) != 4 || errno != 0 || text[0] != '1' || text[1] != '.'
        || text[2] != '5' || text[3] != '0' || text[4] != 0) {
        failures++;
        say("FAIL vsnprintf %f\n");
    }
    char wide[32];
    errno = 0;
    if (into(wide, sizeof wide, "%e|%g|%a", 1.0, 0.5, 1.0) != 23 || errno != 0 || wide[0] != '1'
        || wide[12] != '|' || wide[16] != '|' || wide[17] != '0' || wide[22] != '0' || wide[23] != 0) {
        failures++;
        say("FAIL vsnprintf %e %g %a\n");
    }
    errno = 0;
    if (into(text, sizeof text, "%d", 42) != 2 || errno != 0 || text[0] != '4' || text[1] != '2' || text[2] != 0) {
        failures++;
        say("FAIL vsnprintf %d\n");
    }
    /* quick_exit runs the at_quick_exit handlers last first, never atexit's, then ends through _Exit. */
    if (atexit(never_run) != 0 || at_quick_exit(quick_one) != 0 || at_quick_exit(quick_two) != 0) {
        failures++;
        say("FAIL registering\n");
    }
    if (failures == 0) say("nosbrk: ok\n");
    quick_exit(failures);
}
