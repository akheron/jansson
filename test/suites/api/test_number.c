/*
 * Copyright (c) 2009-2016 Petri Lehtinen <petri@digip.org>
 *
 * Jansson is free software; you can redistribute it and/or modify
 * it under the terms of the MIT license. See LICENSE for details.
 */

#include "util.h"
#include <float.h>
#include <jansson.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef INFINITY
// This test triggers "warning C4756: overflow in constant arithmetic"
// in Visual Studio. This warning is triggered here by design, so disable it.
// (This can only be done on function level so we keep these tests separate)
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4756)
#endif
static void test_inifity() {
    json_t *real = json_real(INFINITY);
    if (real != NULL)
        fail("could construct a real from Inf");

    real = json_real(1.0);
    if (json_real_set(real, INFINITY) != -1)
        fail("could set a real to Inf");

    if (json_real_value(real) != 1.0)
        fail("real value changed unexpectedly");

    json_decref(real);
#ifdef _MSC_VER
#pragma warning(pop)
#endif
}
#endif // INFINITY

static void test_bad_args(void) {
    json_t *txt = json_string("test");

    if (json_integer_value(NULL) != 0)
        fail("json_integer_value did not return 0 for non-integer");
    if (json_integer_value(txt) != 0)
        fail("json_integer_value did not return 0 for non-integer");

    if (!json_integer_set(NULL, 0))
        fail("json_integer_set did not return error for non-integer");
    if (!json_integer_set(txt, 0))
        fail("json_integer_set did not return error for non-integer");

    if (json_real_value(NULL) != 0.0)
        fail("json_real_value did not return 0.0 for non-real");
    if (json_real_value(txt) != 0.0)
        fail("json_real_value did not return 0.0 for non-real");

    if (!json_real_set(NULL, 0.0))
        fail("json_real_set did not return error for non-real");
    if (!json_real_set(txt, 0.0))
        fail("json_real_set did not return error for non-real");

    if (json_number_value(NULL) != 0.0)
        fail("json_number_value did not return 0.0 for non-numeric");
    if (json_number_value(txt) != 0.0)
        fail("json_number_value did not return 0.0 for non-numeric");

    if (txt->refcount != 1)
        fail("unexpected reference count for txt");

    json_decref(txt);
}

/* CMake builds of the tests have no config header; ISO C has setlocale(). */
#if !defined(HAVE_CONFIG_H) || (HAVE_LOCALE_H && defined(HAVE_SETLOCALE))
#include <locale.h>

/* ps_AF.UTF-8 writes the decimal point as U+066B, 2 bytes in UTF-8. Jansson
   swaps '.' for the locale's point before strtod and back after printing. */
static int set_multibyte_point_locale(void) {
    char buf[32];

    if (!setlocale(LC_NUMERIC, "ps_AF.UTF-8") && !setlocale(LC_NUMERIC, "ps_AF.utf8"))
        return 0;
    /* sprintf: the API tests also build with MSVC before 2015, which has no snprintf.
       strlen, not the return value: GCC at -O2 computes that as 2 in any locale. */
    sprintf(buf, "%#.0f", 1.0);
    return strlen(buf) > 2;
}

static void test_multibyte_decimal_point(void) {
    static const char *const reals[] = {
        "1.5",
        "-2.25e3",
        "0.125",
        "1e-7",
        "12345678901234.5",
        "0.1234567890123456789012345678901234567890123",
        /* No output of "%.17g" is longer than this */
        "-2.2250738585072014e-308",
    };
    double expected[sizeof(reals) / sizeof(reals[0])];
    char saved[64], *current;
    size_t i;

    current = setlocale(LC_NUMERIC, NULL);
    if (!current || strlen(current) >= sizeof(saved))
        return;
    strcpy(saved, current);

    setlocale(LC_NUMERIC, "C");
    for (i = 0; i < sizeof(reals) / sizeof(reals[0]); i++)
        expected[i] = strtod(reals[i], NULL);

    if (!set_multibyte_point_locale()) {
        fprintf(stderr, "test_multibyte_decimal_point: skipped, no ps_AF.UTF-8 locale\n");
        setlocale(LC_NUMERIC, saved);
        return;
    }

    for (i = 0; i < sizeof(reals) / sizeof(reals[0]); i++) {
        char doc[64], *dumped;
        json_error_t error;
        json_t *array, *value, *reloaded;

        sprintf(doc, "[%s]", reals[i]); /* every real is under 60 bytes */
        array = json_loads(doc, 0, &error);
        value = json_array_get(array, 0);
        if (!json_is_real(value) || json_real_value(value) != expected[i])
            fail("a real did not load under a multibyte decimal point");

        /* The dump must be plain JSON: '.' and no byte of the locale's point.
           Reloading it in the C locale must give the same value back. */
        dumped = json_dumps(array, JSON_COMPACT);
        if (!dumped)
            fail("a real did not dump under a multibyte decimal point");
        if (strpbrk(dumped, "\xd9\xab"))
            fail("a real dumped with the locale's decimal point");
        setlocale(LC_NUMERIC, "C");
        reloaded = json_loads(dumped, 0, &error);
        if (json_real_value(json_array_get(reloaded, 0)) != expected[i])
            fail("a real dumped under a multibyte decimal point did not reload");
        set_multibyte_point_locale();

        json_decref(reloaded);
        free(dumped);
        json_decref(array);
    }
    setlocale(LC_NUMERIC, saved);
}
#endif

static char *encode_real(double value, size_t flags) {
    json_t *real = json_real(value);
    char *text = json_dumps(real, JSON_ENCODE_ANY | flags);

    if (!text)
        fail("unable to encode a real");
    json_decref(real);
    return text;
}

#if DTOA_ENABLED
static void test_known_reals(void) {
    static const struct {
        double significand;
        int exponent;
        int precision;
        const char *expected;
    } reals[] = {
        {9007199254740991.0, 971, 0, "1.7976931348623157e308"},
        {1.0, -1022, 0, "2.2250738585072014e-308"},
        {4503599627370495.0, -1074, 0, "2.225073858507201e-308"},
        {1.0, -1074, 0, "5e-324"},
        {6004799503160661.0, -54, 0, "0.3333333333333333"},
        {-6004799503160661.0, -54, 0, "-0.3333333333333333"},
        /* The gap to the next smaller double is half of the gap to the next larger. */
        {1.0, -24, 0, "5.960464477539063e-8"},
        /* Two decimals are equally close, and the even one is used. */
        {1.0, -25, 0, "2.9802322387695312e-8"},
        {4503599627370497.0, -2, 0, "1125899906842624.2"},
        {8797368090624000.0, -43, 0, "1000.1449584960938"},
        /* The end of the rounding interval is a shorter decimal. */
        {4503599627370497.0, 2, 0, "1.8014398509481988e16"},
        {4503599627370498.0, 2, 0, "1.801439850948199e16"},
        /* The low bits of the 128-bit multiplication change the last digit. */
        {7787700101222213.0, 4, 0, "1.2460320161955541e17"},
        {7405923706770156.0, -90, 0, "5.9824575276241474e-12"},
        /* A much shorter decimal is close, but it is the next larger double. */
        {4504013061523437.0, 18, 0, "1.1806999999999999e21"},
        {6004799503160661.0, -54, 3, "0.333"},
        {-1234567.0, 0, 2, "-1200000.0"},
        {9007199254740991.0, 971, 5, "1.7977e308"},
    };
    size_t i;

    for (i = 0; i < sizeof(reals) / sizeof(reals[0]); i++) {
        char *text = encode_real(ldexp(reals[i].significand, reals[i].exponent),
                                 JSON_REAL_PRECISION(reals[i].precision));

        if (strcmp(text, reals[i].expected) != 0) {
            fprintf(stderr, "%s, expected %s\n", text, reals[i].expected);
            fail("a real was not encoded with the expected digits");
        }
        free(text);
    }
}
#endif

/* Some Windows C runtimes do not round correctly in sprintf() and strtod(). */
#ifndef _WIN32
/* Copy the significant digits of a number without leading and trailing zeros. */
static void significant_digits(const char *text, char *digits) {
    size_t length = 0;

    for (; *text && *text != 'e'; text++) {
        if (*text >= (length ? '0' : '1') && *text <= '9')
            digits[length++] = *text;
    }
    while (length > 0 && digits[length - 1] == '0')
        length--;
    digits[length] = '\0';
}

static double decode_real(const char *text) {
    json_t *real = json_loads(text, JSON_DECODE_ANY, NULL);
    double value = json_real_value(real);

    if (!json_is_real(real))
        fail("an encoded real was not decoded as a real");
    json_decref(real);
    return value;
}

#if DTOA_ENABLED
/* Compare the digits with the C library's correctly rounded output. */
static void check_shortest_digits(const char *text, double value) {
    char expected[64], expected_digits[64], digits[64];
    int length;

    significant_digits(text, digits);
    length = (int)strlen(digits);
    if (length > 1) {
        sprintf(expected, "%.*e", length - 2, value);
        if (strtod(expected, NULL) == value)
            fail("a real was encoded with too many digits");
    }

    sprintf(expected, "%.*e", length - 1, value);
    significant_digits(expected, expected_digits);
    if (strtod(expected, NULL) == value && strcmp(digits, expected_digits) != 0)
        fail("a real was not encoded with the closest digits");
}
#endif

static void check_default_digits(double value) {
    char *text = encode_real(value, 0);

    if (decode_real(text) != value)
        fail("an encoded real was not decoded as the same value");
#if DTOA_ENABLED
    check_shortest_digits(text, value);
#endif
    free(text);
}

static void check_precision(double value, int precision) {
    char expected[64], expected_digits[64], digits[64];
    char *text = encode_real(value, JSON_REAL_PRECISION(precision));

    sprintf(expected, "%.*e", precision - 1, value);
    significant_digits(expected, expected_digits);
    significant_digits(text, digits);
    if (strcmp(digits, expected_digits) != 0)
        fail("a real was encoded with wrong digits when precision was set");
    if (decode_real(text) != strtod(expected, NULL))
        fail("a real was encoded with a wrong exponent when precision was set");
    free(text);
}

static double random_real(void) {
    static unsigned long state = 1;
    double value = 0;
    int i;

    for (i = 0; i < 4; i++) {
        state = (state * 1103515245UL + 12345UL) & 0x7FFFFFFFUL;
        value = value * 65536 + (double)(state >> 15);
    }
    state = (state * 1103515245UL + 12345UL) & 0x7FFFFFFFUL;
    return ldexp(value, (int)(state >> 15) % 2080 - 1125);
}

static void test_encoded_digits(void) {
    int i;

    check_default_digits(DBL_MAX);

    /* The gap between adjacent doubles changes at powers of two. */
    for (i = -1074; i < 1024; i++) {
        check_default_digits(ldexp(1.0, i));
        check_default_digits(ldexp(1.0 + ldexp(1.0, -52), i));
        check_default_digits(ldexp(1.0 - ldexp(1.0, -53), i));
    }

    /* The midpoint of two adjacent doubles is a shorter decimal than either of
       them, but it is decoded as only one of them. */
    for (i = 0; i < 20; i++)
        check_default_digits(ldexp(1.0, 54) + 4 * i);

    for (i = 0; i < 2000; i++) {
        double value = i % 2 ? random_real() : -random_real();

        check_default_digits(value);
        check_precision(value, 1 + i % 17);
    }
}
#endif

static void run_tests() {
    json_t *integer, *real;
    json_int_t i;
    double d;

    integer = json_integer(5);
    real = json_real(100.1);

    if (!integer)
        fail("unable to create integer");
    if (!real)
        fail("unable to create real");

    i = json_integer_value(integer);
    if (i != 5)
        fail("wrong integer value");

    d = json_real_value(real);
    if (d != 100.1)
        fail("wrong real value");

    d = json_number_value(integer);
    if (d != 5.0)
        fail("wrong number value");
    d = json_number_value(real);
    if (d != 100.1)
        fail("wrong number value");

    json_decref(integer);
    json_decref(real);

#ifdef NAN
    real = json_real(NAN);
    if (real != NULL)
        fail("could construct a real from NaN");

    real = json_real(1.0);
    if (json_real_set(real, NAN) != -1)
        fail("could set a real to NaN");

    if (json_real_value(real) != 1.0)
        fail("real value changed unexpectedly");

    json_decref(real);
#endif

#ifdef INFINITY
    test_inifity();
#endif
    test_bad_args();
#if DTOA_ENABLED
    test_known_reals();
#endif
#ifndef _WIN32
    test_encoded_digits();
#endif
#if !defined(HAVE_CONFIG_H) || (HAVE_LOCALE_H && defined(HAVE_SETLOCALE))
    test_multibyte_decimal_point();
#endif
}
