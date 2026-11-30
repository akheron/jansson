/*
 * Copyright (c) 2009-2016 Petri Lehtinen <petri@digip.org>
 * Copyright (c) 2011-2012 Basile Starynkevitch <basile@starynkevitch.net>
 *
 * Jansson is free software; you can redistribute it and/or modify it
 * under the terms of the MIT license. See LICENSE for details.
 */

#include <stdlib.h>
#include <string.h>

#include "jansson.h"
#include "jansson_private.h"

#ifdef __GLIBC__
#include <malloc.h>
#endif

/* C89 allows these to be macros */
#undef malloc
#undef realloc
#undef free

/* memory function pointers */
static json_malloc_t do_malloc = malloc;
static json_realloc_t do_realloc = realloc;
static json_free_t do_free = free;

/* glibc keeps freed blocks on the heap, so RSS stays at the high-water mark
   after a document is released. Trim only after a meaningful amount of memory
   has been returned to the allocator, and only when the caller is using the
   system malloc/free pair (custom allocators own their own policy). */
#if defined(__GNUC__) || defined(__clang__)
static __thread int jsonp_trim_deferred;
#elif defined(_MSC_VER)
static __declspec(thread) int jsonp_trim_deferred;
#else
static int jsonp_trim_deferred;
#endif

#ifdef __GLIBC__
#define JSONP_TRIM_THRESHOLD ((size_t)64 * 1024)

static size_t jsonp_pending_release;

static void jsonp_note_release(size_t bytes) {
    if (!bytes)
        return;

#if JSON_HAVE_ATOMIC_BUILTINS
    __atomic_add_fetch(&jsonp_pending_release, bytes, __ATOMIC_RELAXED);
#elif JSON_HAVE_SYNC_BUILTINS
    __sync_add_and_fetch(&jsonp_pending_release, bytes);
#else
    jsonp_pending_release += bytes;
#endif
}

static size_t jsonp_load_pending(void) {
#if JSON_HAVE_ATOMIC_BUILTINS
    return __atomic_load_n(&jsonp_pending_release, __ATOMIC_RELAXED);
#elif JSON_HAVE_SYNC_BUILTINS
    return __sync_add_and_fetch(&jsonp_pending_release, 0);
#else
    return jsonp_pending_release;
#endif
}

static void jsonp_clear_pending(void) {
#if JSON_HAVE_ATOMIC_BUILTINS
    __atomic_store_n(&jsonp_pending_release, 0, __ATOMIC_RELAXED);
#elif JSON_HAVE_SYNC_BUILTINS
    __sync_lock_test_and_set(&jsonp_pending_release, 0);
#else
    jsonp_pending_release = 0;
#endif
}

static int jsonp_using_system_alloc(void) {
    return do_malloc == malloc && do_free == free;
}
#endif

void jsonp_trim_defer(int defer) {
    if (defer)
        jsonp_trim_deferred++;
    else if (jsonp_trim_deferred > 0)
        jsonp_trim_deferred--;
}

static void jsonp_trim_heap_internal(int force) {
#ifdef __GLIBC__
    if (jsonp_trim_deferred || !jsonp_using_system_alloc())
        return;

    if (!force && jsonp_load_pending() < JSONP_TRIM_THRESHOLD)
        return;

    jsonp_clear_pending();
    malloc_trim(0);
#else
    (void)force;
    (void)jsonp_trim_deferred;
#endif
}

void jsonp_trim_heap(void) { jsonp_trim_heap_internal(0); }

void jsonp_trim_heap_now(void) { jsonp_trim_heap_internal(1); }

void *jsonp_malloc(size_t size) {
    if (!size)
        return NULL;

    return (*do_malloc)(size);
}

void jsonp_free(void *ptr) {
    if (!ptr)
        return;

#ifdef __GLIBC__
    if (jsonp_using_system_alloc())
        jsonp_note_release(malloc_usable_size(ptr));
#endif

    (*do_free)(ptr);
}

void *jsonp_realloc(void *ptr, size_t originalSize, size_t newSize) {
    void *newMemory;

    if (do_realloc) {
        void *resized = (*do_realloc)(ptr, newSize);

        /* realloc() already released the old block when it moved. The old
           pointer must not be queried after that, so account for the size the
           caller knew about. */
#ifdef __GLIBC__
        if (ptr && resized && resized != ptr)
            jsonp_note_release(originalSize);
#endif

        return resized;
    }

    // realloc emulation using malloc and free
    if (newSize == 0) {
        jsonp_free(ptr);
        return NULL;
    } else {
        newMemory = (*do_malloc)(newSize);

        if ((newMemory != NULL) && (ptr != NULL)) {
            memcpy(newMemory, ptr, (originalSize < newSize) ? originalSize : newSize);

            jsonp_free(ptr);
        }

        return newMemory;
    }
}

char *jsonp_strndup(const char *str, size_t len) {
    char *new_str;

    new_str = jsonp_malloc(len + 1);
    if (!new_str)
        return NULL;

    memcpy(new_str, str, len);
    new_str[len] = '\0';
    return new_str;
}

void json_set_alloc_funcs(json_malloc_t malloc_fn, json_free_t free_fn) {
    do_malloc = malloc_fn;
    do_realloc = NULL;
    do_free = free_fn;
}

void json_set_alloc_funcs2(json_malloc_t malloc_fn, json_realloc_t realloc_fn,
                           json_free_t free_fn) {
    do_malloc = malloc_fn;
    do_realloc = realloc_fn;
    do_free = free_fn;
}

void json_get_alloc_funcs(json_malloc_t *malloc_fn, json_free_t *free_fn) {
    if (malloc_fn)
        *malloc_fn = do_malloc;
    if (free_fn)
        *free_fn = do_free;
}
void json_get_alloc_funcs2(json_malloc_t *malloc_fn, json_realloc_t *realloc_fn,
                           json_free_t *free_fn) {
    if (malloc_fn)
        *malloc_fn = do_malloc;
    if (realloc_fn)
        *realloc_fn = do_realloc;
    if (free_fn)
        *free_fn = do_free;
}
