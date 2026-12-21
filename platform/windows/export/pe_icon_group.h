/**************************************************************************/
/*  pe_icon_group.h                                                       */

#pragma once

#include "core/containers/vector.h"
#include "core/io/file_access.h"

// One picture of an icon, as it is stored in the executable.
struct PeIconImage {
	// 0 means 256 pixels.
	uint8_t width = 0;
	uint8_t height = 0;
	uint8_t palette_colors = 0;
	uint16_t planes = 0;
	uint16_t bits_per_pixel = 32;
	Vector<uint8_t> data;
};

struct PeIconSet {
	Vector<PeIconImage> images;
	// The picture count that the directory announces. Icons made by fallback_icon announce none.
	uint16_t announced_count = 0;
};

// Reads the pictures of a .ico file. A file of another type gives an empty set and an error message.
[[nodiscard]] PeIconSet pe_read_icon_set(const Ref<FileAccess> &in_file);

// Solid blue squares of the usual icon sizes, used when the project has no icon file.
[[nodiscard]] PeIconSet pe_fallback_icon_set();

// The RT_GROUP_ICON resource. Each picture is numbered from 1, the way pe_build_resource_section stores them.
[[nodiscard]] Vector<uint8_t> pe_build_group_icon(const PeIconSet &in_icons);
