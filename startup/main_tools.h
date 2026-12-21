/**************************************************************************/
/*  main_tools.h                                                          */

#pragma once

#ifdef TOOLS_ENABLED

#include "core/containers/bit_field.h"
#include "core/string/ustring.h"
#include "editor/doc/doc_tools.h"
#include "startup/main_cli.h"

// Writes the class reference XML under in_path. Returns the process exit code.
// An implicit path means none was given, so the working folder has to be the repository root.
[[nodiscard]] int run_doc_tool(const String &in_path, bool in_path_is_implicit, BitField<DocTools::GenerateFlags> in_flags);

// Runs the NativeExtension dump and validate options. Returns false when none was asked for.
// Otherwise out_exit_code holds the exit code for the process.
[[nodiscard]] bool run_extension_dump(const StartupOptions &in_options, int &out_exit_code);

#endif // TOOLS_ENABLED
