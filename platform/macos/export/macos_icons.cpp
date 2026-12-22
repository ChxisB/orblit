/**************************************************************************/
/*  macos_icons.cpp                                                       */

#include "macos_icons.h"

#include "backends/png/png_driver_common.h"
#include "core/io/marshalls.h"

namespace {

// A chunk's length counts its own type and length words.
constexpr int ICNS_CHUNK_HEADER = 8;

// Packbits codes below 0x80 copy that many bytes plus one. Codes from 0x80 up
// repeat one byte three or more times.
constexpr int PACKBITS_REPEAT_CODE = 0x80;
constexpr int PACKBITS_SHORTEST_REPEAT = 3;
constexpr int PACKBITS_LONGEST_RUN = 128;

struct MacOSIconChunk {
	const char *type;
	// Set for the sizes stored as compressed RGB with a separate alpha chunk.
	const char *mask_type;
	int side;
};

constexpr MacOSIconChunk MACOS_ICON_CHUNKS[] = {
	{ "ic10", nullptr, 1024 },
	{ "ic09", nullptr, 512 },
	{ "ic14", nullptr, 512 },
	{ "ic08", nullptr, 256 },
	{ "ic13", nullptr, 256 },
	{ "ic07", nullptr, 128 },
	{ "ic12", nullptr, 64 },
	{ "ic11", nullptr, 32 },
	{ "il32", "l8mk", 32 },
	{ "is32", "s8mk", 16 },
};

// One color channel of an RGBA8 image, read pixel by pixel.
struct MacOSChannel {
	const uint8_t *rgba = nullptr;
	int channel = 0;
	int pixels = 0;

	uint8_t at(int in_pixel) const {
		return rgba[in_pixel * 4 + channel];
	}

	bool starts_repeat(int in_pixel) const {
		if (in_pixel + 2 >= pixels) {
			return false;
		}
		// The third pixel is compared with byte `in_pixel` of the whole image,
		// not with this channel. The answer only decides where a literal run
		// stops, so the stream is valid either way. Changing it would change
		// the bytes of every exported icon.
		return at(in_pixel) == at(in_pixel + 1) && rgba[in_pixel] == at(in_pixel + 2);
	}

	int literal_length(int in_start) const {
		int end = in_start;
		while (end < pixels && end - in_start < PACKBITS_LONGEST_RUN && !starts_repeat(end)) {
			end++;
		}
		return end - in_start;
	}

	int repeat_length(int in_start) const {
		int end = in_start;
		while (end < pixels && end - in_start < PACKBITS_LONGEST_RUN && at(end) == at(in_start)) {
			end++;
		}
		return end - in_start;
	}
};

// Returns how many pixels the appended codes cover.
int macos_append_repeat(const MacOSChannel &in_channel, int in_pixel, Vector<uint8_t> &r_data) {
	const uint8_t value = in_channel.at(in_pixel);
	const int count = in_channel.repeat_length(in_pixel);
	if (count >= PACKBITS_SHORTEST_REPEAT) {
		r_data.push_back(PACKBITS_REPEAT_CODE + count - PACKBITS_SHORTEST_REPEAT);
		r_data.push_back(value);
		return count;
	}
	// Too short for a repeat code, so it goes out as a literal run.
	r_data.push_back(count - 1);
	for (int i = 0; i < count; i++) {
		r_data.push_back(value);
	}
	return count;
}

void macos_append_chunk(const char *in_type, const Vector<uint8_t> &in_payload, Vector<uint8_t> &r_icns) {
	const int start = r_icns.size();
	r_icns.resize(start + ICNS_CHUNK_HEADER);
	memcpy(r_icns.ptrw() + start, in_type, 4);
	// Lengths are big endian.
	encode_uint32(BSWAP32(uint32_t(ICNS_CHUNK_HEADER + in_payload.size())), r_icns.ptrw() + start + 4);
	r_icns.append_array(in_payload);
}

void macos_append_compressed_icon(const MacOSIconChunk &in_chunk, const Vector<uint8_t> &in_rgba, Vector<uint8_t> &r_icns) {
	Vector<uint8_t> rgb;
	for (int channel = 0; channel < 3; channel++) {
		macos_packbits_encode_channel(in_rgba, channel, in_chunk.side, rgb);
	}
	// The macOS icon decoder corrupts the last value it reads, so the stream
	// ends with one it can spare.
	rgb.push_back(0x00);
	macos_append_chunk(in_chunk.type, rgb, r_icns);

	Vector<uint8_t> alpha;
	alpha.resize(in_chunk.side * in_chunk.side);
	uint8_t *out = alpha.ptrw();
	for (int i = 0; i < alpha.size(); i++) {
		out[i] = in_rgba[i * 4 + 3];
	}
	macos_append_chunk(in_chunk.mask_type, alpha, r_icns);
}

void macos_append_icon(const MacOSIconChunk &in_chunk, const Ref<Image> &in_image, Vector<uint8_t> &r_icns) {
	if (in_chunk.mask_type) {
		macos_append_compressed_icon(in_chunk, in_image->get_data(), r_icns);
		return;
	}
	Vector<uint8_t> png;
	// A size that fails to encode is left out of the file.
	if (PNGDriverCommon::image_to_png(in_image, png) == OK) {
		macos_append_chunk(in_chunk.type, png, r_icns);
	}
}

} // namespace

void macos_packbits_encode_channel(const Vector<uint8_t> &in_rgba, int in_channel, int in_side, Vector<uint8_t> &r_data) {
	const MacOSChannel channel{ in_rgba.ptr(), in_channel, in_side * in_side };
	int pixel = 0;
	while (pixel < channel.pixels) {
		const int literal = channel.literal_length(pixel);
		if (literal > 0) {
			r_data.push_back(literal - 1);
			for (const int end = pixel + literal; pixel < end; pixel++) {
				r_data.push_back(channel.at(pixel));
			}
		}
		if (pixel < channel.pixels) {
			pixel += macos_append_repeat(channel, pixel, r_data);
		}
	}
}

Vector<uint8_t> macos_build_icns(const Ref<Image> &in_icon, Image::Interpolation in_interpolation) {
	Vector<uint8_t> icns;
	icns.resize(ICNS_CHUNK_HEADER);
	memcpy(icns.ptrw(), "icns", 4);
	for (const MacOSIconChunk &chunk : MACOS_ICON_CHUNKS) {
		Ref<Image> image = in_icon->duplicate();
		image->convert(Image::FORMAT_RGBA8);
		image->resize(chunk.side, chunk.side, in_interpolation);
		macos_append_icon(chunk, image, icns);
	}
	// The file length is only known now.
	encode_uint32(BSWAP32(uint32_t(icns.size())), icns.ptrw() + 4);
	return icns;
}
