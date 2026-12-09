/**************************************************************************/
/*  test_theora.cpp                                                       */

#ifdef TOOLS_ENABLED

#include "../editor/movie_writer_ogv.h"

#include "core/io/file_access.h"
#include "core/io/image.h"

namespace TestTheora {

namespace {

struct ClipWriter final : public MovieWriterOGV {
	using MovieWriterOGV::write_begin;
	using MovieWriterOGV::write_end;
	using MovieWriterOGV::write_frame;
};

void write_clip(const String &in_path) {
	Vector<int32_t> silence;
	silence.resize_initialized(1600 * 2);
	const Ref<Image> picture = Image::create_empty(64, 48, false, Image::FORMAT_RGB8);

	ClipWriter *writer = heap_new(ClipWriter);
	writer->write_begin(Size2i(64, 48), 30, in_path);
	writer->write_frame(picture, silence.ptr());
	writer->write_end();
	heap_delete(writer);
}

// Header pages sit at granule position 0 and data pages do not.
int64_t headers_size(const Vector<uint8_t> &in_clip) {
	int64_t at = 0;
	while (at + 27 <= in_clip.size()) {
		const uint8_t *page = in_clip.ptr() + at;
		uint64_t granule = 0;
		memcpy(&granule, page + 6, sizeof(granule));
		if (granule != 0) {
			break;
		}
		int64_t length = 27 + page[26];
		for (int i = 0; i < page[26]; i++) {
			length += page[27 + i];
		}
		at += length;
	}
	return at;
}

} // namespace

void write_headers_only_clip(const String &in_path) {
	write_clip(in_path);
	const Vector<uint8_t> clip = FileAccess::get_file_as_bytes(in_path);
	const Ref<FileAccess> out = FileAccess::open(in_path, FileAccess::WRITE);
	out->store_buffer(clip.ptr(), headers_size(clip));
}

} // namespace TestTheora

#endif // TOOLS_ENABLED
