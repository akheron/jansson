#include <jansson.h>
#include <string.h>

#include "util.h"

static int malloc_called = 0;
static int free_called = 0;
static size_t malloc_used = 0;

/* helpers */
static void create_and_free_complex_object() {
    json_t *obj;

    obj = json_pack("{s:i,s:n,s:b,s:b,s:{s:s},s:[i,i,i]}", "foo", 42, "bar", "baz", 1,
                    "qux", 0, "alice", "bar", "baz", "bob", 9, 8, 7);

    json_decref(obj);
}

static void create_and_free_object_with_oom() {
    int i;
    char key[4];
    json_t *obj = json_object();

    for (i = 0; i < 10; i++) {
        snprintf(key, sizeof key, "%d", i);
        json_object_set_new(obj, key, json_integer(i));
    }

    json_decref(obj);
}

static void *my_malloc(size_t size) {
    malloc_called = 1;
    return malloc(size);
}

static void my_free(void *ptr) {
    free_called = 1;
    free(ptr);
}

static void test_simple() {
    json_malloc_t mfunc = NULL;
    json_free_t ffunc = NULL;

    json_set_alloc_funcs(my_malloc, my_free);
    json_get_alloc_funcs(&mfunc, &ffunc);
    create_and_free_complex_object();

    if (malloc_called != 1 || free_called != 1 || mfunc != my_malloc || ffunc != my_free)
        fail("Custom allocation failed");
}

static void *oom_malloc(size_t size) {
    if (malloc_used + size > 800)
        return NULL;

    malloc_used += size;
    return malloc(size);
}

static void oom_free(void *ptr) {
    free_called++;
    free(ptr);
}

static void test_oom() {
    free_called = 0;
    json_set_alloc_funcs(oom_malloc, oom_free);
    create_and_free_object_with_oom();

    if (free_called == 0)
        fail("Allocation with OOM failed");
}

/*
  Test the secure memory functions code given in the API reference
  documentation, but by using plain memset instead of
  guaranteed_memset().
*/

static void *secure_malloc(size_t size) {
    /* Store the memory area size in the beginning of the block */
    void *ptr = malloc(size + 8);
    if (!ptr)
        return NULL;
    *((size_t *)ptr) = size;
    return (char *)ptr + 8;
}

static void secure_free(void *ptr) {
    size_t size;

    ptr = (char *)ptr - 8;
    size = *((size_t *)ptr);

    /*guaranteed_*/ memset(ptr, 0, size + 8);
    free(ptr);
}

static void test_secure_funcs(void) {
    json_set_alloc_funcs(secure_malloc, secure_free);
    create_and_free_complex_object();
}

static void test_bad_args(void) {
    /* The result of this test is not crashing. */
    json_get_alloc_funcs(NULL, NULL);
}

/*
  An allocator with a byte budget, like oom_malloc above, that also puts a
  guard area after every block so that a write past the end of an allocation
  is noticed.
*/

#define GUARD_HEAD 16
#define GUARD_TAIL 32

static size_t guard_used = 0;
static size_t guard_budget = 0;
static int guard_overrun = 0;

static void *guard_malloc(size_t size) {
    unsigned char *block;

    if (guard_used + size > guard_budget)
        return NULL;

    block = (unsigned char *)malloc(GUARD_HEAD + size + GUARD_TAIL);
    if (!block)
        return NULL;

    guard_used += size;
    *((size_t *)block) = size;
    memset(block + GUARD_HEAD + size, 0x5a, GUARD_TAIL);

    return block + GUARD_HEAD;
}

static void guard_free(void *ptr) {
    unsigned char *block = (unsigned char *)ptr - GUARD_HEAD;
    size_t size = *((size_t *)block);
    size_t i;

    for (i = 0; i < GUARD_TAIL; i++) {
        if (block[GUARD_HEAD + size + i] != 0x5a)
            guard_overrun = 1;
    }

    free(block);
}

/*
  The decoder scans a token into a buffer that it grows as it goes and then
  reads the token back from that buffer, so running out of memory in the
  middle of a long token has to stop the scan.
*/
static void test_oom_load(void) {
    const char *text = "{\"aaaaaaaaaaaaaaaaaaaa\": \"bbbbbbbbbbbbbbbbbbbb\"}";
    json_t *json;
    size_t budget;

    json_set_alloc_funcs(guard_malloc, guard_free);

    /* Raise the budget until the document parses, so that every allocation
       the decoder makes gets to fail once. */
    for (budget = 0; budget <= 4096; budget++) {
        guard_used = 0;
        guard_budget = budget;

        json = json_loads(text, 0, NULL);
        json_decref(json);

        if (guard_overrun)
            fail("decoding wrote past the end of an allocation");

        if (json)
            return;
    }

    fail("the document did not parse within the budget");
}

static void run_tests() {
    test_simple();
    test_secure_funcs();
    test_oom();
    test_bad_args();
    test_oom_load();
}
