/**************************************************************************/
/*  editor_system_info.h                                                  */

#pragma once

#include "core/containers/vector.h"
#include "core/math/vector2i.h"
#include "core/string/ustring.h"

// Text for the system information that About and the bug report copy button show. The editor gathers
// the facts and these functions only turn them into text.
namespace EditorSystemInfo {

struct ScreenFacts {
	Size2i size;
	float refresh_rate = 0.0f;
};

// Official builds show the version alone. Other builds add the short commit hash, or "unknown".
String engine_label(const String &in_version, const String &in_build, const String &in_hash);

String platform_label(const String &in_distribution, const String &in_version, const String &in_session_type);

// `in_driver` is empty on platforms that have no named display driver.
String display_label(const String &in_driver, bool in_single_window, const Vector<ScreenFacts> &in_screens);

// Both names come from the engine in lower case. Unknown names are kept as they are.
String rendering_label(const String &in_driver, const String &in_method, bool in_gles_over_gl);

// `in_driver_info` holds either nothing or the driver name and its version.
String graphics_label(const String &in_device_type, const String &in_adapter, const Vector<String> &in_driver_info);

String processor_label(const String &in_name, int in_threads);

// Empty when the system does not report its memory.
String memory_label(int64_t in_bytes);

String audio_label(const String &in_driver, int in_mix_rate, const String &in_speakers);

String join_parts(const Vector<String> &in_parts);

} // namespace EditorSystemInfo
