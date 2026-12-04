/**************************************************************************/
/*  pe_icon_group.cpp                                                     */

#include "pe_icon_group.h"

#include "pe_bytes.h"

#include "core/io/image.h"

namespace {

// The sizes in pixels. A size of 0 stands for 256.
constexpr uint8_t FALLBACK_SIZES[] = { 16, 32, 48, 64, 128, 0 };
constexpr uint32_t FALLBACK_COLOR = 0x478cbfff;
constexpr uint32_t ICON_FILE_HEADER = 0x10000;

PeIconImage read_directory_entry(const Ref<FileAccess> &in_file, uint32_t &out_size, uint32_t &out_offset) {
	PeIconImage image;
	image.width = in_file->get_8();
	image.height = in_file->get_8();
	image.palette_colors = in_file->get_8();
	in_file->get_8(); // Reserved.
	image.planes = in_file->get_16();
	image.bits_per_pixel = in_file->get_16();
	out_size = in_file->get_32();
	out_offset = in_file->get_32();
	return image;
}

} // namespace

PeIconSet pe_read_icon_set(const Ref<FileAccess> &in_file) {
	PeIconSet set;
	// Two reserved bytes, then the type 1 for an icon.
	if (in_file->get_32() != ICON_FILE_HEADER) {
		RETURN_VALUE_AFTER_ERROR_MSG(set, "Wrong icon file type.");
	}

	set.announced_count = in_file->get_16();
	Vector<uint32_t> sizes;
	Vector<uint32_t> offsets;
	for (uint16_t i = 0; i < set.announced_count; i++) {
		uint32_t size = 0;
		uint32_t offset = 0;
		set.images.push_back(read_directory_entry(in_file, size, offset));
		sizes.push_back(size);
		offsets.push_back(offset);
	}

	for (int i = 0; i < set.images.size(); i++) {
		set.images.write[i].data.resize(sizes[i]);
		in_file->seek(offsets[i]);
		in_file->get_buffer(set.images.write[i].data.ptrw(), set.images[i].data.size());
	}
	return set;
}

PeIconSet pe_fallback_icon_set() {
	PeIconSet set;
	for (const uint8_t size : FALLBACK_SIZES) {
		const int pixels = size ? size : 256;
		Ref<Image> image = Image::create_empty(pixels, pixels, false, Image::FORMAT_RGB8);
		image->fill(Color::hex(FALLBACK_COLOR));

		PeIconImage entry;
		entry.width = size;
		entry.height = size;
		entry.bits_per_pixel = 24;
		entry.data = image->save_png_to_buffer();
		set.images.push_back(entry);
	}
	return set;
}

Vector<uint8_t> pe_build_group_icon(const PeIconSet &in_icons) {
	PeByteWriter group;
	group.u16(0).u16(1).u16(in_icons.announced_count);
	for (int i = 0; i < in_icons.images.size(); i++) {
		const PeIconImage &image = in_icons.images[i];
		group.u8(image.width).u8(image.height).u8(image.palette_colors).u8(0);
		group.u16(image.planes).u16(image.bits_per_pixel);
		group.u32(image.data.size()).u16(i + 1);
	}
	return group.data();
}
