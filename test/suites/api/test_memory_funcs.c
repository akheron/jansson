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
  Releasing a value stored in an object or an array can drop the last
  reference to the container itself. The allocator below keeps every freed
  block, filled with a pattern, until the check at the end of each step, so a
  write to the container after it was freed, or a block freed twice, is
  reported instead of going unnoticed.
*/

#define TRACKED_MAX 256
static void *tracked_ptr[TRACKED_MAX];
static size_t tracked_size[TRACKED_MAX];
static int tracked_count = 0;
static int freed_twice = 0;

static void *tracking_malloc(size_t size) {
    unsigned char *block = (unsigned char *)malloc(size + sizeof(size_t));

    if (!block)
        return NULL;

    memcpy(block, &size, sizeof(size_t));
    return block + sizeof(size_t);
}

static void tracking_free(void *ptr) {
    unsigned char *block = (unsigned char *)ptr - sizeof(size_t);
    size_t size;
    int i;

    for (i = 0; i < tracked_count; i++) {
        if (tracked_ptr[i] == ptr) {
            freed_twice = 1;
            return;
        }
    }

    memcpy(&size, block, sizeof(size_t));
    memset(ptr, 0x55, size);

    if (tracked_count == TRACKED_MAX) {
        free(block);
        return;
    }

    /* Held back, not freed, so that a later write to it is still visible. */
    tracked_ptr[tracked_count] = ptr;
    tracked_size[tracked_count] = size;
    tracked_count++;
}

static void tracking_start(void) {
    tracked_count = 0;
    freed_twice = 0;
    json_set_alloc_funcs(tracking_malloc, tracking_free);
}

static void tracking_stop(const char *what) {
    int i, intact = 1;
    size_t j;

    for (i = 0; i < tracked_count && intact; i++) {
        for (j = 0; j < tracked_size[i]; j++) {
            if (((unsigned char *)tracked_ptr[i])[j] != 0x55) {
                intact = 0;
                break;
            }
        }
    }

    for (i = 0; i < tracked_count; i++)
        free((unsigned char *)tracked_ptr[i] - sizeof(size_t));

    tracked_count = 0;

    if (freed_twice) {
        failhdr;
        fprintf(stderr, "%s freed a block twice\n", what);
        exit(1);
    }

    if (!intact) {
        failhdr;
        fprintf(stderr, "%s wrote to a freed block\n", what);
        exit(1);
    }
}

/* Builds parent -> child -> parent and drops the caller's reference to
   parent. The returned child is live, but the only reference to it is the one
   that the value stored in it keeps alive. */
static json_t *cycle_child(int as_array) {
    json_t *parent = json_object();
    json_t *child = as_array ? json_array() : json_object();

    if (!parent || !child)
        fail("unable to create objects");

    if (json_object_set_new(parent, "child", child))
        fail("unable to set child");

    if (as_array ? json_array_append(child, parent)
                 : json_object_set(child, "parent", parent))
        fail("unable to set parent");

    json_decref(parent);

    return child;
}

static void test_release_last_reference(void) {
    json_t *child;
    void *iter;

    tracking_start();
    child = cycle_child(0);
    if (json_object_del(child, "parent"))
        fail("json_object_del failed");
    tracking_stop("json_object_del");

    tracking_start();
    child = cycle_child(0);
    if (json_object_set_new(child, "parent", json_integer(1)))
        fail("json_object_set_new failed");
    tracking_stop("json_object_set_new");

    tracking_start();
    child = cycle_child(0);
    iter = json_object_iter(child);
    if (!iter)
        fail("unable to get an iterator");
    if (json_object_iter_set_new(child, iter, json_integer(1)))
        fail("json_object_iter_set_new failed");
    tracking_stop("json_object_iter_set_new");

    tracking_start();
    child = cycle_child(0);
    if (json_object_clear(child))
        fail("json_object_clear failed");
    tracking_stop("json_object_clear");

    tracking_start();
    child = cycle_child(1);
    if (json_array_remove(child, 0))
        fail("json_array_remove failed");
    tracking_stop("json_array_remove");

    tracking_start();
    child = cycle_child(1);
    if (json_array_set_new(child, 0, json_integer(1)))
        fail("json_array_set_new failed");
    tracking_stop("json_array_set_new");

    tracking_start();
    child = cycle_child(1);
    if (json_array_clear(child))
        fail("json_array_clear failed");
    tracking_stop("json_array_clear");
}

static void run_tests() {
    test_simple();
    test_secure_funcs();
    test_oom();
    test_bad_args();
    test_release_last_reference();
}
