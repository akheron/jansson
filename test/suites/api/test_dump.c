/*
 * Copyright (c) 2009-2016 Petri Lehtinen <petri@digip.org>
 *
 * Jansson is free software; you can redistribute it and/or modify
 * it under the terms of the MIT license. See LICENSE for details.
 */

#include "jansson_private_config.h"

#include <jansson.h>
#include <string.h>
#ifdef HAVE_UNISTD_H
#include <unistd.h>
#endif
#include "util.h"
#ifdef __MINGW32__
#include <fcntl.h>
#define pipe(fds) _pipe(fds, 1024, _O_BINARY)
#endif

static int encode_null_callback(const char *buffer, size_t size, void *data) {
    (void)buffer;
    (void)size;
    (void)data;
    return 0;
}

static void encode_null() {
    if (json_dumps(NULL, JSON_ENCODE_ANY) != NULL)
        fail("json_dumps didn't fail for NULL");

    if (json_dumpb(NULL, NULL, 0, JSON_ENCODE_ANY) != 0)
        fail("json_dumpb didn't fail for NULL");

    if (json_dumpf(NULL, stderr, JSON_ENCODE_ANY) != -1)
        fail("json_dumpf didn't fail for NULL");

#ifdef HAVE_UNISTD_H
    if (json_dumpfd(NULL, STDERR_FILENO, JSON_ENCODE_ANY) != -1)
        fail("json_dumpfd didn't fail for NULL");
#endif

    /* Don't test json_dump_file to avoid creating a file */

    if (json_dump_callback(NULL, encode_null_callback, NULL, JSON_ENCODE_ANY) != -1)
        fail("json_dump_callback didn't fail for NULL");
}

static void encode_twice() {
    /* Encode an empty object/array, add an item, encode again */

    json_t *json;
    char *result;

    json = json_object();
    result = json_dumps(json, 0);
    if (!result || strcmp(result, "{}"))
        fail("json_dumps failed");
    free(result);

    json_object_set_new(json, "foo", json_integer(5));
    result = json_dumps(json, 0);
    if (!result || strcmp(result, "{\"foo\": 5}"))
        fail("json_dumps failed");
    free(result);

    json_decref(json);

    json = json_array();
    result = json_dumps(json, 0);
    if (!result || strcmp(result, "[]"))
        fail("json_dumps failed");
    free(result);

    json_array_append_new(json, json_integer(5));
    result = json_dumps(json, 0);
    if (!result || strcmp(result, "[5]"))
        fail("json_dumps failed");
    free(result);

    json_decref(json);
}

static void circular_references() {
    /* Construct a JSON object/array with a circular reference:

       object: {"a": {"b": {"c": <circular reference to $.a>}}}
       array: [[[<circular reference to the $[0] array>]]]

       Encode it, remove the circular reference and encode again.
    */

    json_t *json;
    char *result;

    json = json_object();
    json_object_set_new(json, "a", json_object());
    json_object_set_new(json_object_get(json, "a"), "b", json_object());
    json_object_set(json_object_get(json_object_get(json, "a"), "b"), "c",
                    json_object_get(json, "a"));

    if (json_dumps(json, 0))
        fail("json_dumps encoded a circular reference!");

    json_object_del(json_object_get(json_object_get(json, "a"), "b"), "c");

    result = json_dumps(json, 0);
    if (!result || strcmp(result, "{\"a\": {\"b\": {}}}"))
        fail("json_dumps failed!");
    free(result);

    json_decref(json);

    json = json_array();
    json_array_append_new(json, json_array());
    json_array_append_new(json_array_get(json, 0), json_array());
    json_array_append(json_array_get(json_array_get(json, 0), 0),
                      json_array_get(json, 0));

    if (json_dumps(json, 0))
        fail("json_dumps encoded a circular reference!");

    json_array_remove(json_array_get(json_array_get(json, 0), 0), 0);

    result = json_dumps(json, 0);
    if (!result || strcmp(result, "[[[]]]"))
        fail("json_dumps failed!");
    free(result);

    json_decref(json);
}

static void encode_other_than_array_or_object() {
    /* Encoding anything other than array or object should only
     * succeed if the JSON_ENCODE_ANY flag is used */

    json_t *json;
    char *result;

    json = json_string("foo");
    if (json_dumps(json, 0) != NULL)
        fail("json_dumps encoded a string!");
    if (json_dumpf(json, NULL, 0) == 0)
        fail("json_dumpf encoded a string!");
    if (json_dumpfd(json, -1, 0) == 0)
        fail("json_dumpfd encoded a string!");

    result = json_dumps(json, JSON_ENCODE_ANY);
    if (!result || strcmp(result, "\"foo\"") != 0)
        fail("json_dumps failed to encode a string with JSON_ENCODE_ANY");

    free(result);
    json_decref(json);

    json = json_integer(42);
    if (json_dumps(json, 0) != NULL)
        fail("json_dumps encoded an integer!");
    if (json_dumpf(json, NULL, 0) == 0)
        fail("json_dumpf encoded an integer!");
    if (json_dumpfd(json, -1, 0) == 0)
        fail("json_dumpfd encoded an integer!");

    result = json_dumps(json, JSON_ENCODE_ANY);
    if (!result || strcmp(result, "42") != 0)
        fail("json_dumps failed to encode an integer with JSON_ENCODE_ANY");

    free(result);
    json_decref(json);
}

static int encode_using_Custom_dump_Function_callback(char *buffer, size_t size,
                                                      double data, int precision) {
    long intValue;

    (void)buffer;
    (void)size;
    (void)data;
    (void)precision;
    intValue = (long)data; /* Always round down to the nearest integer. */
    return sprintf(buffer, "%ld.%d", intValue, precision);
}

static int encode_using_negative_dump_result_callback(char *buffer, size_t size,
                                                      double data, int precision) {
    (void)buffer;
    (void)size;
    (void)data;
    (void)precision;
    return -1;
}

static int encode_using_oversized_dump_result_callback(char *buffer, size_t size,
                                                       double data, int precision) {
    (void)buffer;
    (void)size;
    (void)data;
    (void)precision;
    return 25;
}

static void encode_using_Custom_dump_Function() {
    /* Encode real numbers using a custom dump function */

    json_t *json;
    char *result;

    json = json_real(3.14159);
    result = json_dumps(json, JSON_ENCODE_ANY | JSON_REAL_PRECISION(6));
    if (!result || strcmp(result, "3.14159") != 0)
        fail("json_dumps failed to encode a real number");

    free(result);
    json_decref(json);

    json_set_dump_real_funcs(encode_using_Custom_dump_Function_callback);

    json = json_real(36.14159);
    result = json_dumps(json, JSON_ENCODE_ANY | JSON_REAL_PRECISION(6));
    if (!result || strcmp(result, "36.6") != 0)
        fail("json_dumps failed to encode a real number");

    json_set_dump_real_funcs(NULL);

    free(result);
    json_decref(json);

    json = json_real(3.14159);
    result = json_dumps(json, JSON_ENCODE_ANY | JSON_REAL_PRECISION(6));
    if (!result || strcmp(result, "3.14159") != 0)
        fail("json_set_dump_real_funcs(NULL) did not restore default formatting");

    free(result);
    json_decref(json);

    json_set_dump_real_funcs(encode_using_negative_dump_result_callback);
    json = json_real(36.14159);
    if (json_dumps(json, JSON_ENCODE_ANY | JSON_REAL_PRECISION(6)) != NULL)
        fail("json_dumps accepted a negative custom real formatting length");
    json_set_dump_real_funcs(NULL);
    json_decref(json);

    json_set_dump_real_funcs(encode_using_oversized_dump_result_callback);
    json = json_real(36.14159);
    if (json_dumps(json, JSON_ENCODE_ANY | JSON_REAL_PRECISION(6)) != NULL)
        fail("json_dumps accepted an oversized custom real formatting length");
    json_set_dump_real_funcs(NULL);
    json_decref(json);
}

static void escape_slashes() {
    /* Test dump escaping slashes */

    json_t *json;
    char *result;

    json = json_object();
    json_object_set_new(json, "url", json_string("https://github.com/akheron/jansson"));

    result = json_dumps(json, 0);
    if (!result || strcmp(result, "{\"url\": \"https://github.com/akheron/jansson\"}"))
        fail("json_dumps failed to not escape slashes");

    free(result);

    result = json_dumps(json, JSON_ESCAPE_SLASH);
    if (!result ||
        strcmp(result, "{\"url\": \"https:\\/\\/github.com\\/akheron\\/jansson\"}"))
        fail("json_dumps failed to escape slashes");

    free(result);
    json_decref(json);
}

static void encode_nul_byte() {
    json_t *json;
    char *result;

    json = json_stringn("nul byte \0 in string", 20);
    result = json_dumps(json, JSON_ENCODE_ANY);
    if (!result || memcmp(result, "\"nul byte \\u0000 in string\"", 27))
        fail("json_dumps failed to dump an embedded NUL byte");

    free(result);
    json_decref(json);
}

static void encode_unicode_escapes() {
    json_t *json = json_string("\x1f\xe4\xb8\xad\xf0\x90\x80\x80\xf4\x8f\xbf\xbf");
    char *result = json_dumps(json, JSON_ENCODE_ANY | JSON_ENSURE_ASCII);

    if (!result || strcmp(result, "\"\\u001F\\u4E2D\\uD800\\uDC00\\uDBFF\\uDFFF\""))
        fail("json_dumps failed to escape Unicode code points");

    free(result);
    json_decref(json);
}

static void dump_file() {
    json_t *json;
    int result;

    result = json_dump_file(NULL, "", 0);
    if (result != -1)
        fail("json_dump_file succeeded with invalid args");

    json = json_object();
    result = json_dump_file(json, "json_dump_file.json", 0);
    if (result != 0)
        fail("json_dump_file failed");

    json_decref(json);
    remove("json_dump_file.json");
}

static void dumpb() {
    char buf[2];
    json_t *obj;
    size_t size;

    obj = json_object();

    size = json_dumpb(obj, buf, sizeof(buf), 0);
    if (size != 2 || strncmp(buf, "{}", 2))
        fail("json_dumpb failed");

    json_decref(obj);
    obj = json_pack("{s:s}", "foo", "bar");

    size = json_dumpb(obj, buf, sizeof(buf), JSON_COMPACT);
    if (size != 13)
        fail("json_dumpb size check failed");

    json_decref(obj);
}

static void dumpfd() {
#ifdef HAVE_UNISTD_H
    int fds[2] = {-1, -1};
    json_t *a, *b;

    if (pipe(fds))
        fail("pipe() failed");

    a = json_pack("{s:s}", "foo", "bar");

    if (json_dumpfd(a, fds[1], 0))
        fail("json_dumpfd() failed");
    close(fds[1]);

    b = json_loadfd(fds[0], 0, NULL);
    if (!b)
        fail("json_loadfd() failed");
    close(fds[0]);

    if (!json_equal(a, b))
        fail("json_equal() failed for fd test");

    json_decref(a);
    json_decref(b);
#endif
}

static void embed() {
    static const char *plains[] = {"{\"bar\":[],\"foo\":{}}", "[[],{}]", "{}", "[]",
                                   NULL};

    size_t i;

    for (i = 0; plains[i]; i++) {
        const char *plain = plains[i];
        json_t *parse = NULL;
        char *embed = NULL;
        size_t psize = 0;
        size_t esize = 0;

        psize = strlen(plain) - 2;
        embed = calloc(1, psize);
        parse = json_loads(plain, 0, NULL);
        esize =
            json_dumpb(parse, embed, psize, JSON_COMPACT | JSON_SORT_KEYS | JSON_EMBED);
        json_decref(parse);
        if (esize != psize)
            fail("json_dumpb(JSON_EMBED) returned an invalid size");
        if (strncmp(plain + 1, embed, esize) != 0)
            fail("json_dumps(JSON_EMBED) returned an invalid value");
        free(embed);
    }
}

static json_t *build_nested_array(int depth) {
    json_t *json = json_array();
    int i;

    for (i = 1; i < depth; i++) {
        json_t *outer = json_array();
        json_array_append_new(outer, json);
        json = outer;
    }

    return json;
}

static void max_depth() {
    json_t *json;
    char *result;

    /* A structure nested exactly to the limit must still serialize. */
    json = build_nested_array(JSON_PARSER_MAX_DEPTH);
    result = json_dumps(json, 0);
    if (!result)
        fail("json_dumps failed for a structure within the depth limit");
    free(result);
    json_decref(json);

    /* A structure nested deeper than the limit must fail cleanly rather
       than overflow the stack. */
    json = build_nested_array(JSON_PARSER_MAX_DEPTH + 100);
    if (json_dumps(json, 0) != NULL)
        fail("json_dumps didn't fail for a too deeply nested structure");
    json_decref(json);
}

static void *small_malloc(size_t size) {
    /* Refuse anything big enough to hold the long key below. */
    if (size > 1024)
        return NULL;
    return malloc(size);
}

static void key_out_of_memory(size_t flags) {
    char key[4096];
    json_t *json;
    char *result;

    memset(key, 'k', sizeof(key) - 1);
    key[sizeof(key) - 1] = '\0';

    json = json_object();
    json_object_set_new(json, key, json_integer(1));
    json_object_set_new(json, "a", json_integer(2));

    /* The buffer cannot grow for the key, but the ": " and values after it
       would still fit: json_dumps must fail, not return {": 1, "a": 2}. */
    json_set_alloc_funcs(small_malloc, free);
    result = json_dumps(json, flags);
    json_set_alloc_funcs(malloc, free);

    if (result) {
        free(result);
        fail("json_dumps succeeded although an object key could not be written");
    }
    json_decref(json);
}

static void dump_key_out_of_memory() {
    key_out_of_memory(0);
    key_out_of_memory(JSON_SORT_KEYS);
}

static void dump_key_invalid_utf8() {
    json_t *json = json_object();
    char *result;

    /* The _nocheck setters leave UTF-8 to the caller. A key dump_string
       refuses fails the dump, as an invalid string value already does,
       rather than printing {": 1, "x": 2}. */
    json_object_set_new_nocheck(json, "ab\xff", json_integer(1));
    json_object_set_new(json, "x", json_integer(2));

    result = json_dumps(json, 0);
    if (result) {
        free(result);
        fail("json_dumps succeeded with an invalid UTF-8 object key");
    }
    result = json_dumps(json, JSON_SORT_KEYS);
    if (result) {
        free(result);
        fail("json_dumps succeeded with an invalid UTF-8 object key (sorted)");
    }
    json_decref(json);
}

static void run_tests() {
    encode_null();
    encode_twice();
    circular_references();
    encode_other_than_array_or_object();
    encode_using_Custom_dump_Function();
    escape_slashes();
    encode_nul_byte();
    encode_unicode_escapes();
    dump_file();
    dumpb();
    dumpfd();
    embed();
    max_depth();
    dump_key_out_of_memory();
    dump_key_invalid_utf8();
}
