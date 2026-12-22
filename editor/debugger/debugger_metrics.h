/**************************************************************************/
/*  debugger_metrics.h                                                    */

#pragma once

#include "editor/debugger/editor_profiler.h"
#include "editor/debugger/editor_visual_profiler.h"
#include "systems/debugger/systems_debugger.h"

class EditorPropertyNameProcessor;

// Turns the profiler frames a game sends into what the profiler tabs draw.
namespace DebuggerMetrics {

// The frame times first, then one category per server, then script functions.
EditorProfiler::Metric script_metric(const SystemsDebugger::SystemsProfilerFrame &in_frame, const HashMap<int, String> &in_signatures, const EditorPropertyNameProcessor &in_names);

EditorVisualProfiler::Metric visual_metric(const SystemsDebugger::VisualProfilerFrame &in_frame);

} // namespace DebuggerMetrics
