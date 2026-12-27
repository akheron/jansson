Jansson examples
================

This directory contains simple example programs that use Jansson.

To build and run ``simple_parse`` from the Jansson source root with CMake
3.13 or later and a single-config generator such as Unix Makefiles::

    cmake -S . -B build -DJANSSON_EXAMPLES=ON
    cmake --build build --target simple_parse
    ./build/bin/simple_parse

If Jansson is installed and ``pkg-config`` can find it, you can instead
compile and link the example from the source root::

    cc -o simple_parse examples/simple_parse.c $(pkg-config --cflags --libs jansson)
    ./simple_parse

For a shared library installed outside the default search path, make sure
the runtime linker can find it.

At the prompt, enter a JSON object or array on one line, for example
``{"answer": 42}``.
