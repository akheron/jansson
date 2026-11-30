/*
 * Copyright (c) 2009-2016 Petri Lehtinen <petri@digip.org>
 *
 * Jansson is free software; you can redistribute it and/or modify
 * it under the terms of the MIT license. See LICENSE for details.
 */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "strbuffer.h"
#include "jansson_private.h"
#include <stdlib.h>
#include <string.h>

#define STRBUFFER_MIN_SIZE 16
#define STRBUFFER_FACTOR   2
#define STRBUFFER_SIZE_MAX ((size_t)(-1))

int strbuffer_init(strbuffer_t *strbuff) {
    strbuff->size = STRBUFFER_MIN_SIZE;
    strbuff->length = 0;

    strbuff->value = jsonp_malloc(strbuff->size);
    if (!strbuff->value)
        return -1;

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

const char *strbuffer_value(const strbuffer_t *strbuff) { return strbuff->value; }

char *strbuffer_steal_value(strbuffer_t *strbuff) {
    char *result = strbuff->value;
    strbuff->value = NULL;
    return result;
}

int strbuffer_steal_exact(strbuffer_t *strbuff, size_t length, char **out) {
    char *shrunk;
    char *result;
    size_t old_size;
    size_t exact = length + 1;

    if (!strbuff->value || length >= strbuff->size)
        return -1;

    strbuff->value[length] = '\0';
    old_size = strbuff->size;
    shrunk = jsonp_realloc(strbuff->value, old_size, exact);
    if (shrunk) {
        strbuff->value = shrunk;
        strbuff->size = exact;
    }

    result = strbuff->value;
    strbuff->value = NULL;
    strbuff->size = 0;
    strbuff->length = 0;

    if (strbuffer_init(strbuff)) {
        strbuff->value = result;
        strbuff->size = shrunk ? exact : old_size;
        strbuff->length = length;
        return -1;
    }

    *out = result;

    /* Drop the geometric spare of a large token before the next allocation. */
    if (old_size >= (size_t)64 * 1024 && old_size > exact)
        jsonp_trim_heap_now();

    return 0;
}

int strbuffer_append_byte(strbuffer_t *strbuff, char byte) {
    return strbuffer_append_bytes(strbuff, &byte, 1);
}

int strbuffer_append_bytes(strbuffer_t *strbuff, const char *data, size_t size) {
    if (size >= strbuff->size - strbuff->length) {
        size_t new_size;
        char *new_value;

        /* avoid integer overflow */
        if (size > STRBUFFER_SIZE_MAX - 1 ||
            strbuff->length > STRBUFFER_SIZE_MAX - 1 - size)
            return -1;

        /* Small buffers double. Past 4KiB grow by half so a copying realloc
           overlaps less and the spare above the final size stays smaller.
           That lowers the peak RSS of a large string or dump. */
        if (strbuff->size >= 4096) {
            if (strbuff->size > STRBUFFER_SIZE_MAX - strbuff->size / 2)
                new_size = STRBUFFER_SIZE_MAX;
            else
                new_size = strbuff->size + strbuff->size / 2;
        } else if (strbuff->size <= STRBUFFER_SIZE_MAX / STRBUFFER_FACTOR) {
            new_size = strbuff->size * STRBUFFER_FACTOR;
        } else {
            new_size = STRBUFFER_SIZE_MAX;
        }

        if (new_size < strbuff->length + size + 1)
            new_size = strbuff->length + size + 1;

        new_value = jsonp_realloc(strbuff->value, strbuff->size, new_size);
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
