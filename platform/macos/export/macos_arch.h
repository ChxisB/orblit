/**************************************************************************/
/*  macos_arch.h                                                          */

#pragma once

#include "editor/export/lipo.h"

// How an export treats the binaries it copies and signs.
// `in_architecture` is the preset value: "universal", "arm64" or "x86_64".

// False only for a one-architecture build given a binary made for another.
[[nodiscard]] bool macos_cputype_fits(uint32_t in_cputype, const String &in_architecture);

// The index of the architecture's slice, or -1. A universal build takes no slice.
[[nodiscard]] int macos_find_arch_slice(const LipO &in_lipo, const String &in_architecture);

// The template's binary for one build of one architecture.
[[nodiscard]] String macos_template_binary_name(bool in_debug, const String &in_architecture);

// Whether an export takes this template binary. `in_file` is its path inside the
// bundle. A universal build takes every binary of its kind, and any other build
// also takes the universal one.
[[nodiscard]] bool macos_is_wanted_template_binary(const String &in_file, bool in_debug, const String &in_architecture);

// Signed as code by name: a dylib, a framework or anything with no extension.
[[nodiscard]] bool macos_is_signable_extension(const String &in_extension);
