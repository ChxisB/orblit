/**************************************************************************/
/*  editor_save_support.h                                                 */

#pragma once

#include "core/io/resource_saver.h"
#include "editor/settings/editor_settings.h"

namespace EditorSaveSupport {

// Text files above this size usually carry binary data as Base64, which makes them slow to save and to load.
constexpr int64_t LARGE_TEXT_FILE_BYTES = 512'000;

// The flags every editor save uses. Binary compression follows the editor setting.
[[nodiscard]] inline int get_resource_save_flags() {
	const int compress = GET_EDITOR_SETTING("filesystem/on_save/compress_binary_resources") ? ResourceSaver::FLAG_COMPRESS : 0;
	return compress | ResourceSaver::FLAG_REPLACE_SUBRESOURCE_PATHS;
}

} //namespace EditorSaveSupport
