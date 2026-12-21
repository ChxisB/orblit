/**************************************************************************/
/*  windows_ico.h                                                         */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/vector.h"
#include "core/io/image.h"

// A picture of an icon file with the fields of its directory row.
struct WindowsIconImage {
	Vector<uint8_t> data;
	uint8_t palette_colors = 0;
	uint16_t planes = 0;
	uint16_t bits_per_pixel = 32;
};

// Pictures keyed by the one byte size field of the directory row. The key 0 stands for 256 pixels.
using WindowsIconImages = HashMap<uint8_t, WindowsIconImage>;

// The sizes an exported executable gets. 0 is 256 pixels.
constexpr uint8_t WINDOWS_ICON_SIZES[] = { 16, 32, 48, 64, 128, 0 };

[[nodiscard]] int windows_icon_pixels(uint8_t in_size_field);

// Reads the square pictures of a .ico file.
[[nodiscard]] Error windows_ico_read(const String &in_path, WindowsIconImages &out_images);

// Scales one image to every size in WINDOWS_ICON_SIZES and stores each as PNG data.
[[nodiscard]] Error windows_ico_render(const Ref<Image> &in_source, Image::Interpolation in_interpolation, WindowsIconImages &out_images);

// Pixel sizes from WINDOWS_ICON_SIZES that have no picture.
[[nodiscard]] Vector<int> windows_ico_missing_sizes(const WindowsIconImages &in_images);

// Writes the pictures that have a size in WINDOWS_ICON_SIZES. Fails when there are none.
[[nodiscard]] Error windows_ico_write(const String &in_path, const WindowsIconImages &in_images);
