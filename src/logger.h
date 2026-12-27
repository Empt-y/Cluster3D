// Copyright © 2023-2026 Cory Petkovsek, Roope Palmroos, and Contributors.

#ifndef LOGGER_H
#define LOGGER_H

#include "constants.h"

// Prints messages to the console. INFO is only shown when Godot runs with --verbose
#define LOG_ERROR(...) UtilityFunctions::push_error(__VA_ARGS__)
#define LOG_WARN(...) UtilityFunctions::push_warning(__VA_ARGS__)
#define LOG_INFO(...) UtilityFunctions::print_verbose(__VA_ARGS__)
#define LOG(level, ...) LOG_##level(__class__, ":", __func__, ":", __LINE__, ": ", __VA_ARGS__)

#endif // LOGGER_H
