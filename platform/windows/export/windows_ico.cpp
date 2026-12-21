/**************************************************************************/
/*  windows_ico.cpp                                                       */

#include "windows_ico.h"

#include "core/io/file_access.h"

namespace {

constexpr uint16_t ICO_TYPE = 1;
constexpr uint32_t ICO_HEADER_SIZE = 6;
constexpr uint32_t ICO_ENTRY_SIZE = 16;

int count_present(const WindowsIconImages &in_images) {
	int count = 0;
	for (const uint8_t size : WINDOWS_ICON_SIZES) {
		count += in_images.has(size) ? 1 : 0;
	}
	return count;
}

void write_directory(const Ref<FileAccess> &in_file, const WindowsIconImages &in_images, int in_count) {
	in_file->store_16(0); // Reserved.
	in_file->store_16(ICO_TYPE);
	in_file->store_16(in_count);

	uint32_t offset = ICO_HEADER_SIZE + ICO_ENTRY_SIZE * in_count;
	for (const uint8_t size : WINDOWS_ICON_SIZES) {
		if (!in_images.has(size)) {
			continue;
		}
		const WindowsIconImage &image = in_images[size];
		in_file->store_8(size); // Width.
		in_file->store_8(size); // Height.
		in_file->store_8(image.palette_colors);
		in_file->store_8(0); // Reserved.
		in_file->store_16(image.planes);
		in_file->store_16(image.bits_per_pixel);
		in_file->store_32(image.data.size());
		in_file->store_32(offset);
		offset += image.data.size();
	}
}

} // namespace

int windows_icon_pixels(uint8_t in_size_field) {
	return in_size_field == 0 ? 256 : in_size_field;
}

Error windows_ico_read(const String &in_path, WindowsIconImages &out_images) {
	Error error;
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ, &error);
	if (error != OK) {
		return error;
	}

	file->get_16(); // Reserved.
	const uint16_t type = file->get_16();
	const uint16_t count = file->get_16();
	RETURN_VALUE_IF(type != ICO_TYPE, ERR_CANT_OPEN);

	for (uint16_t i = 0; i < count; i++) {
		const uint16_t width = file->get_8();
		const uint16_t height = file->get_8();
		WindowsIconImage image;
		image.palette_colors = file->get_8();
		file->get_8(); // Reserved.
		image.planes = file->get_16();
		image.bits_per_pixel = file->get_16();
		const uint32_t size = file->get_32();
		const uint32_t offset = file->get_32();
		if (width != height) {
			continue;
		}

		const uint64_t next_row = file->get_position();
		image.data.resize(size);
		file->seek(offset);
		file->get_buffer(image.data.ptrw(), size);
		file->seek(next_row);
		out_images[width] = image;
	}
	return OK;
}

Error windows_ico_render(const Ref<Image> &in_source, Image::Interpolation in_interpolation, WindowsIconImages &out_images) {
	for (const uint8_t size : WINDOWS_ICON_SIZES) {
		const int pixels = windows_icon_pixels(size);
		Ref<Image> scaled = in_source->duplicate();
		RETURN_VALUE_IF(scaled.is_null() || scaled->is_empty(), ERR_CANT_OPEN);
		scaled->resize(pixels, pixels, in_interpolation);
		out_images[size].data = scaled->save_png_to_buffer();
	}
	return OK;
}

Vector<int> windows_ico_missing_sizes(const WindowsIconImages &in_images) {
	Vector<int> missing;
	for (const uint8_t size : WINDOWS_ICON_SIZES) {
		if (!in_images.has(size)) {
			missing.push_back(windows_icon_pixels(size));
		}
	}
	return missing;
}

Error windows_ico_write(const String &in_path, const WindowsIconImages &in_images) {
	const int count = count_present(in_images);
	RETURN_VALUE_IF(count == 0, ERR_CANT_OPEN);

	Error error;
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE, &error);
	if (error != OK) {
		return error;
	}

	write_directory(file, in_images, count);
	for (const uint8_t size : WINDOWS_ICON_SIZES) {
		if (in_images.has(size)) {
			const Vector<uint8_t> &data = in_images[size].data;
			file->store_buffer(data.ptr(), data.size());
		}
	}
	return OK;
}
