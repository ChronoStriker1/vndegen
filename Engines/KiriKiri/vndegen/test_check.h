#pragma once

#include <cstdio>
#include <string>

static int failures;

static void check(bool ok, const std::string &what)
{
    printf("%s: %s\n", ok ? "pass" : "FAIL", what.c_str());
    if (!ok)
        failures++;
}
