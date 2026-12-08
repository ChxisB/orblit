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
	DisplayList(Context &p_context, SwfTimeline &p_timeline) :
			context(p_context), timeline(p_timeline) {}

	// PlaceObject2 and PlaceObject3. Their filters, blend mode and clip actions follow the
	// fields read here, and the caller skips the rest of the tag.
	void place(SwfReader &r_tag, bool p_version_3) {
		const uint8_t flags = r_tag.u8();
		const uint8_t flags_3 = p_version_3 ? r_tag.u8() : 0;
		const int depth = r_tag.u16();
		const bool has_character = flags & 0x02;
		const bool has_move = flags & 0x01;
		_skip_class_name(r_tag, p_version_3, flags_3, has_character);
		const int character = has_character ? r_tag.u16() : 0;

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
		_read_fields(r_tag, flags, item);
		if (r_tag.ok()) {
			items[depth] = item;
		}
	}

	void remove(int p_depth) { items.erase(p_depth); }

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
	static void _skip_class_name(SwfReader &r_tag, bool p_version_3, uint8_t p_flags_3, bool p_has_character) {
		if (p_version_3 && ((p_flags_3 & 0x08) || ((p_flags_3 & 0x10) && p_has_character))) {
			r_tag.skip_string();
		}
	}

	static void _read_fields(SwfReader &r_tag, uint8_t p_flags, SwfItem &r_item) {
		if (p_flags & 0x04) {
			r_item.transform = r_tag.matrix();
		}
		if (p_flags & 0x08) {
			r_item.color = r_tag.color_transform();
		}
		if (p_flags & 0x10) {
			r_tag.u16();
		}
		if (p_flags & 0x20) {
			r_tag.skip_string();
		}
		if (p_flags & 0x40) {
			r_item.is_mask = r_tag.u16() > 0;
		}
	}
};

Error read_tags(SwfReader &r_reader, Context &r_context, SwfTimeline &r_timeline, bool p_in_sprite);

Error read_define_shape(SwfReader &r_tag, int p_version, Context &r_context) {
	const int id = r_tag.u16();
	(void)r_tag.rect(); // Skip the shape bounds.
	if (p_version == 4) {
		(void)r_tag.rect(); // Skip the edge bounds.
		r_tag.u8();
	}
	SwfShape shape;
	if (!SwfShapeReader::read(r_tag, p_version, shape)) {
		return ERR_FILE_CORRUPT;
	}
	r_context.data.shapes[id] = shape;
	return OK;
}

Error read_define_sprite(SwfReader &r_tag, Context &r_context) {
	const int id = r_tag.u16();
	r_tag.u16();
	SwfTimeline sprite;
	const Error err = read_tags(r_tag, r_context, sprite, true);
	if (err == OK && !sprite.frames.is_empty()) {
		r_context.data.sprites[id] = sprite;
	}
	return err;
}

Error read_tag(int p_code, SwfReader &r_tag, Context &r_context, DisplayList &r_list, bool p_in_sprite) {
	switch (p_code) {
		case TAG_SHOW_FRAME:
			return r_list.show_frame();
		case TAG_DEFINE_SHAPE:
			return read_define_shape(r_tag, 1, r_context);
		case TAG_DEFINE_SHAPE_2:
			return read_define_shape(r_tag, 2, r_context);
		case TAG_DEFINE_SHAPE_3:
			return read_define_shape(r_tag, 3, r_context);
		case TAG_DEFINE_SHAPE_4:
			return read_define_shape(r_tag, 4, r_context);
		case TAG_SET_BACKGROUND_COLOR:
			r_context.data.background = r_tag.rgb(false);
			break;
		case TAG_PLACE_OBJECT_2:
			r_list.place(r_tag, false);
			break;
		case TAG_PLACE_OBJECT_3:
			r_list.place(r_tag, true);
			break;
		case TAG_REMOVE_OBJECT:
			r_tag.u16();
			r_list.remove(r_tag.u16());
			break;
		case TAG_REMOVE_OBJECT_2:
			r_list.remove(r_tag.u16());
			break;
		case TAG_DEFINE_SPRITE:
			// Sprites do not nest in a valid file, and a loop of them would never end.
			return p_in_sprite ? ERR_FILE_CORRUPT : read_define_sprite(r_tag, r_context);
		default:
			break;
	}
	return r_tag.ok() ? OK : ERR_FILE_CORRUPT;
}

Error read_tags(SwfReader &r_reader, Context &r_context, SwfTimeline &r_timeline, bool p_in_sprite) {
	DisplayList list(r_context, r_timeline);
	while (!r_reader.at_end()) {
		const uint16_t header = r_reader.u16();
		int64_t length = header & 0x3f;
		if (length == 0x3f) {
			length = r_reader.u32();
		}
		if (!r_reader.ok() || length > r_reader.remaining()) {
			return ERR_FILE_CORRUPT;
		}
		const int code = header >> 6;
		SwfReader tag = r_reader.take(length);
		if (code == 0) {
			break;
		}
		const Error err = read_tag(code, tag, r_context, list, p_in_sprite);
		if (err != OK) {
			return err;
		}
	}
	return OK;
}

Error read_body(const Vector<uint8_t> &p_body, SwfData &r_data) {
	SwfReader reader(p_body.ptr(), p_body.size());
	r_data.stage = reader.rect();
	r_data.frame_rate = reader.u16() / 256.0;
	reader.u16();
	if (!reader.ok()) {
		return ERR_FILE_CORRUPT;
	}
	Context context{ r_data };
	return read_tags(reader, context, r_data.root, false);
}

} // namespace

Error SwfParser::parse(const Vector<uint8_t> &p_bytes, SwfData &r_data) {
	if (p_bytes.size() < 8) {
		return ERR_FILE_CORRUPT;
	}
	const uint8_t *header = p_bytes.ptr();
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
		body = p_bytes.slice(8);
	} else {
		body.resize(length - 8);
		const int64_t size = Compression::decompress(body.ptrw(), body.size(), header + 8, p_bytes.size() - 8, Compression::MODE_DEFLATE);
		if (size < 0) {
			return ERR_FILE_CORRUPT;
		}
		body.resize(size);
	}
	return read_body(body, r_data);
}
