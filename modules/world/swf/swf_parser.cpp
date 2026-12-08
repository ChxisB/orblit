/**************************************************************************/
/*  swf_parser.cpp                                                        */

#include "swf_parser.h"

#include "swf_reader.h"
#include "swf_shape.h"

#include "core/containers/rb_map.h"
#include "core/io/compression.h"

namespace {

// A file that inflates to more than this is refused before it is allocated.
constexpr int64_t MAX_BODY_SIZE = 256 * 1024 * 1024;
// A display list is copied for every frame, so this caps what one file can ask for.
constexpr int MAX_SNAPSHOT_ITEMS = 1 << 20;

enum Tag {
	TAG_SHOW_FRAME = 1,
	TAG_DEFINE_SHAPE = 2,
	TAG_REMOVE_OBJECT = 5,
	TAG_SET_BACKGROUND_COLOR = 9,
	TAG_DEFINE_SHAPE_2 = 22,
	TAG_PLACE_OBJECT_2 = 26,
	TAG_REMOVE_OBJECT_2 = 28,
	TAG_DEFINE_SHAPE_3 = 32,
	TAG_DEFINE_SPRITE = 39,
	TAG_PLACE_OBJECT_3 = 70,
	TAG_DEFINE_SHAPE_4 = 83,
};

struct Context {
	SwfData &data;
	int snapshot_items = 0;
};

// The objects on one timeline while its tags are read. Each ShowFrame copies it into a frame.
class DisplayList {
	Context &context;
	SwfTimeline &timeline;
	RBMap<int, SwfItem> items;

public:
	DisplayList(Context &in_context_arg, SwfTimeline &in_timeline) :
			context(in_context_arg), timeline(in_timeline) {}

	// PlaceObject2 and PlaceObject3. Their filters, blend mode and clip actions follow the
	// fields read here, and the caller skips the rest of the tag.
	void place(SwfReader &out_tag, bool in_version_3) {
		const uint8_t flags = out_tag.u8();
		const uint8_t flags_3 = in_version_3 ? out_tag.u8() : 0;
		const int depth = out_tag.u16();
		const bool has_character = flags & 0x02;
		const bool has_move = flags & 0x01;
		_skip_class_name(out_tag, in_version_3, flags_3, has_character);
		const int character = has_character ? out_tag.u16() : 0;

		const RBMap<int, SwfItem>::Element *old = items.find(depth);
		if (!has_character && (!has_move || !old)) {
			return;
		}
		SwfItem item = (has_move && old) ? old->value() : SwfItem();
		item.depth = depth;
		if (has_character) {
			item.character = character;
			item.since = timeline.frames.size();
		}
		_read_fields(out_tag, flags, item);
		if (out_tag.ok()) {
			items[depth] = item;
		}
	}

	void remove(int in_depth) { items.erase(in_depth); }

	Error show_frame() {
		Vector<SwfItem> frame;
		for (const KeyValue<int, SwfItem> &entry : items) {
			frame.push_back(entry.value);
		}
		context.snapshot_items += frame.size() + 1;
		if (context.snapshot_items > MAX_SNAPSHOT_ITEMS) {
			return ERR_FILE_CORRUPT;
		}
		timeline.frames.push_back(frame);
		return OK;
	}

private:
	// PlaceObject3 names a class when it has the flag, or when it has an image and a character.
	static void _skip_class_name(SwfReader &out_tag, bool in_version_3, uint8_t in_flags_3, bool in_has_character) {
		if (in_version_3 && ((in_flags_3 & 0x08) || ((in_flags_3 & 0x10) && in_has_character))) {
			out_tag.skip_string();
		}
	}

	static void _read_fields(SwfReader &out_tag, uint8_t in_flags_arg, SwfItem &out_item) {
		if (in_flags_arg & 0x04) {
			out_item.transform = out_tag.matrix();
		}
		if (in_flags_arg & 0x08) {
			out_item.color = out_tag.color_transform();
		}
		if (in_flags_arg & 0x10) {
			out_tag.u16();
		}
		if (in_flags_arg & 0x20) {
			out_tag.skip_string();
		}
		if (in_flags_arg & 0x40) {
			out_item.is_mask = out_tag.u16() > 0;
		}
	}
};

Error read_tags(SwfReader &out_reader, Context &out_context_arg, SwfTimeline &out_timeline, bool in_in_sprite);

Error read_define_shape(SwfReader &out_tag, int in_version_arg, Context &out_context_arg) {
	const int id = out_tag.u16();
	(void)out_tag.rect(); // Skip the shape bounds.
	if (in_version_arg == 4) {
		(void)out_tag.rect(); // Skip the edge bounds.
		out_tag.u8();
	}
	SwfShape shape;
	if (!SwfShapeReader::read(out_tag, in_version_arg, shape)) {
		return ERR_FILE_CORRUPT;
	}
	out_context_arg.data.shapes[id] = shape;
	return OK;
}

Error read_define_sprite(SwfReader &out_tag, Context &out_context_arg) {
	const int id = out_tag.u16();
	out_tag.u16();
	SwfTimeline sprite;
	const Error err = read_tags(out_tag, out_context_arg, sprite, true);
	if (err == OK && !sprite.frames.is_empty()) {
		out_context_arg.data.sprites[id] = sprite;
	}
	return err;
}

Error read_tag(int in_code_arg, SwfReader &out_tag, Context &out_context_arg, DisplayList &out_list, bool in_in_sprite) {
	switch (in_code_arg) {
		case TAG_SHOW_FRAME:
			return out_list.show_frame();
		case TAG_DEFINE_SHAPE:
			return read_define_shape(out_tag, 1, out_context_arg);
		case TAG_DEFINE_SHAPE_2:
			return read_define_shape(out_tag, 2, out_context_arg);
		case TAG_DEFINE_SHAPE_3:
			return read_define_shape(out_tag, 3, out_context_arg);
		case TAG_DEFINE_SHAPE_4:
			return read_define_shape(out_tag, 4, out_context_arg);
		case TAG_SET_BACKGROUND_COLOR:
			out_context_arg.data.background = out_tag.rgb(false);
			break;
		case TAG_PLACE_OBJECT_2:
			out_list.place(out_tag, false);
			break;
		case TAG_PLACE_OBJECT_3:
			out_list.place(out_tag, true);
			break;
		case TAG_REMOVE_OBJECT:
			out_tag.u16();
			out_list.remove(out_tag.u16());
			break;
		case TAG_REMOVE_OBJECT_2:
			out_list.remove(out_tag.u16());
			break;
		case TAG_DEFINE_SPRITE:
			// Sprites do not nest in a valid file, and a loop of them would never end.
			return in_in_sprite ? ERR_FILE_CORRUPT : read_define_sprite(out_tag, out_context_arg);
		default:
			break;
	}
	return out_tag.ok() ? OK : ERR_FILE_CORRUPT;
}

Error read_tags(SwfReader &out_reader, Context &out_context_arg, SwfTimeline &out_timeline, bool in_in_sprite) {
	DisplayList list(out_context_arg, out_timeline);
	while (!out_reader.at_end()) {
		const uint16_t header = out_reader.u16();
		int64_t length = header & 0x3f;
		if (length == 0x3f) {
			length = out_reader.u32();
		}
		if (!out_reader.ok() || length > out_reader.remaining()) {
			return ERR_FILE_CORRUPT;
		}
		const int code = header >> 6;
		SwfReader tag = out_reader.take(length);
		if (code == 0) {
			break;
		}
		const Error err = read_tag(code, tag, out_context_arg, list, in_in_sprite);
		if (err != OK) {
			return err;
		}
	}
	return OK;
}

Error read_body(const Vector<uint8_t> &in_body, SwfData &out_data_arg) {
	SwfReader reader(in_body.ptr(), in_body.size());
	out_data_arg.stage = reader.rect();
	out_data_arg.frame_rate = reader.u16() / 256.0;
	reader.u16();
	if (!reader.ok()) {
		return ERR_FILE_CORRUPT;
	}
	Context context{ out_data_arg };
	return read_tags(reader, context, out_data_arg.root, false);
}

} // namespace

Error SwfParser::parse(const Vector<uint8_t> &in_bytes_arg, SwfData &out_data_arg) {
	if (in_bytes_arg.size() < 8) {
		return ERR_FILE_CORRUPT;
	}
	const uint8_t *header = in_bytes_arg.ptr();
	if (header[1] != 'W' || header[2] != 'S' || (header[0] != 'F' && header[0] != 'C' && header[0] != 'Z')) {
		return ERR_FILE_UNRECOGNIZED;
	}
	if (header[0] == 'Z') {
		return ERR_UNAVAILABLE;
	}
	const int64_t length = int64_t(header[4]) | (int64_t(header[5]) << 8) | (int64_t(header[6]) << 16) | (int64_t(header[7]) << 24);
	if (length < 8 || length - 8 > MAX_BODY_SIZE) {
		return ERR_FILE_CORRUPT;
	}

	Vector<uint8_t> body;
	if (header[0] == 'F') {
		body = in_bytes_arg.slice(8);
	} else {
		body.resize(length - 8);
		const int64_t size = Compression::decompress(body.ptrw(), body.size(), header + 8, in_bytes_arg.size() - 8, Compression::MODE_DEFLATE);
		if (size < 0) {
			return ERR_FILE_CORRUPT;
		}
		body.resize(size);
	}
	return read_body(body, out_data_arg);
}
