/*
 * Copyright (c) 2009-2016 Petri Lehtinen <petri@digip.org>
 *
 * Jansson is free software; you can redistribute it and/or modify
 * it under the terms of the MIT license. See LICENSE for details.
 */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

/* Enable the optional bounds annotations in jansson.h when this file is
 * itself compiled with -fbounds-safety. */
#if defined(__has_feature)
#if __has_feature(bounds_safety)
#include <ptrcheck.h>
#define JANSSON_ENABLE_BOUNDS_SAFETY_ANNOTATIONS 1
/* jsonp_malloc() and jsonp_realloc() return unchecked pointers: attach the
 * size that was requested. */
#define STRBUFFER_FORGE_BIDI(ptr, len) __unsafe_forge_bidi_indexable(char *, (ptr), (len))
/* The value is kept NUL terminated by the functions below. */
#define STRBUFFER_FORGE_NUL(ptr) __unsafe_forge_null_terminated(const char *, (ptr))
#endif
#endif
#ifndef STRBUFFER_FORGE_BIDI
#define STRBUFFER_FORGE_BIDI(ptr, len) (ptr)
#define STRBUFFER_FORGE_NUL(ptr)       (ptr)
#endif

#include "jansson_private.h"
#include "strbuffer.h"
#include <stdlib.h>
#include <string.h>

#define STRBUFFER_MIN_SIZE 16
#define STRBUFFER_FACTOR   2
#define STRBUFFER_SIZE_MAX ((size_t)(-1))

int strbuffer_init(strbuffer_t *strbuff) {
    char *value;

    value = STRBUFFER_FORGE_BIDI(jsonp_malloc(STRBUFFER_MIN_SIZE), STRBUFFER_MIN_SIZE);
    if (!value) {
        /* Leave the strbuffer empty, so that strbuffer_close() still works. */
        strbuff->value = NULL;
        strbuff->size = 0;
        strbuff->length = 0;
        return -1;
    }

    /* Store the value together with its size (see strbuffer.h). */
    strbuff->value = value;
    strbuff->size = STRBUFFER_MIN_SIZE;
    strbuff->length = 0;

    /* initialize to empty */
    strbuff->value[0] = '\0';
    return 0;
}

void strbuffer_close(strbuffer_t *strbuff) {
    if (strbuff->value)
        jsonp_free(strbuff->value);

    strbuff->size = 0;
    strbuff->length = 0;
    strbuff->value = NULL;
}

void strbuffer_clear(strbuffer_t *strbuff) {
    strbuff->length = 0;
    strbuff->value[0] = '\0';
}

const char *strbuffer_value(const strbuffer_t *strbuff) {
    return STRBUFFER_FORGE_NUL(strbuff->value);
}

char *strbuffer_steal_value(strbuffer_t *strbuff) {
    char *result = strbuff->value;
    size_t size = strbuff->size;

    /* The caller may still read size and length, so keep them. */
    strbuff->value = NULL;
    strbuff->size = size;
    return result;
}

int strbuffer_append_byte(strbuffer_t *strbuff, char byte) {
    return strbuffer_append_bytes(strbuff, &byte, 1);
}

int strbuffer_append_bytes(strbuffer_t *strbuff, const char *JANSSON_COUNTED(size) data,
                           size_t size) {
    if (size >= strbuff->size - strbuff->length) {
        size_t new_size;
        char *new_value;

        /* avoid integer overflow */
        if (strbuff->size > STRBUFFER_SIZE_MAX / STRBUFFER_FACTOR ||
            size > STRBUFFER_SIZE_MAX - 1 ||
            strbuff->length > STRBUFFER_SIZE_MAX - 1 - size)
            return -1;

        new_size = max(strbuff->size * STRBUFFER_FACTOR, strbuff->length + size + 1);

        new_value = STRBUFFER_FORGE_BIDI(
            jsonp_realloc(strbuff->value, strbuff->size, new_size), new_size);
        if (!new_value)
            return -1;

        strbuff->value = new_value;
        strbuff->size = new_size;
    }

    memcpy(strbuff->value + strbuff->length, data, size);
    strbuff->length += size;
    strbuff->value[strbuff->length] = '\0';

    return 0;
}

char strbuffer_pop(strbuffer_t *strbuff) {
    if (strbuff->length > 0) {
        char c = strbuff->value[--strbuff->length];
        strbuff->value[strbuff->length] = '\0';
        return c;
    } else
        return '\0';
}
