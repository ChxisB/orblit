/**************************************************************************/
/*  test_swf.h                                                            */

#pragma once

#include "../swf_loader.h"
#include "../swf_movie.h"
#include "../swf_player.h"

#include "core/io/compression.h"
#include "core/io/file_access.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/signal_watcher.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestSwf {

// Writes the bytes of a SWF file field by field. Bit fields run from the high bit down.
class Bytes {
	Vector<uint8_t> out;
	uint32_t pending = 0;
	int pending_bits = 0;

public:
	Bytes &bits(uint32_t in_value, int in_count) {
		for (int i = in_count - 1; i >= 0; i--) {
			pending = (pending << 1) | ((in_value >> i) & 1);
			if (++pending_bits == 8) {
				out.push_back(pending);
				pending = 0;
				pending_bits = 0;
			}
		}
		return *this;
	}

	Bytes &signed_bits(int32_t in_value, int in_count) { return bits(uint32_t(in_value) & ((1u << in_count) - 1), in_count); }

	Bytes &align() {
		while (pending_bits != 0) {
			bits(0, 1);
		}
		return *this;
	}

	Bytes &u8(int in_value) { return align().bits(in_value, 8); }
	Bytes &u16(int in_value) { return u8(in_value & 0xff).u8(in_value >> 8); }
	Bytes &u32(uint32_t in_value) { return u16(in_value & 0xffff).u16(in_value >> 16); }
	Bytes &rgb(int in_r_arg, int in_g, int in_b_arg) { return u8(in_r_arg).u8(in_g).u8(in_b_arg); }

	Bytes &append(const Bytes &in_other) {
		align();
		out.append_array(in_other.bytes());
		return *this;
	}

	Bytes &rect(int in_x_min, int in_x_max, int in_y_min, int in_y_max) {
		align().bits(20, 5);
		return signed_bits(in_x_min, 20).signed_bits(in_x_max, 20).signed_bits(in_y_min, 20).signed_bits(in_y_max, 20).align();
	}

	Bytes &matrix(int in_x_arg, int in_y_arg) {
		align().bits(0, 2).bits(16, 5);
		return signed_bits(in_x_arg, 16).signed_bits(in_y_arg, 16).align();
	}

	// A record header, then the body.
	Bytes &tag(int in_code_arg, const Bytes &in_body) {
		const Vector<uint8_t> body = in_body.bytes();
		if (body.size() < 63) {
			u16((in_code_arg << 6) | body.size());
		} else {
			u16((in_code_arg << 6) | 63).u32(body.size());
		}
		return append(in_body);
	}

	Vector<uint8_t> bytes() const {
		Bytes copy = *this;
		copy.align();
		return copy.out;
	}
};

// The records of a shape. Positions are in twips, 20 to a pixel.
class Path {
	Bytes records;

public:
	// A style change. A fill or line of -1 leaves it as it was, and 0 turns it off.
	Path &change(bool in_move, int in_x_arg, int in_y_arg, int in_fill_0, int in_fill_1, int in_line) {
		records.bits(0, 1).bits((in_line >= 0 ? 8 : 0) | (in_fill_1 >= 0 ? 4 : 0) | (in_fill_0 >= 0 ? 2 : 0) | (in_move ? 1 : 0), 5);
		if (in_move) {
			records.bits(16, 5).signed_bits(in_x_arg, 16).signed_bits(in_y_arg, 16);
		}
		if (in_fill_0 >= 0) {
			records.bits(in_fill_0, 2);
		}
		if (in_fill_1 >= 0) {
			records.bits(in_fill_1, 2);
		}
		if (in_line >= 0) {
			records.bits(in_line, 1);
		}
		return *this;
	}

	Path &line(int in_dx, int in_dy) {
		records.bits(3, 2).bits(10, 4).bits(1, 1).signed_bits(in_dx, 12).signed_bits(in_dy, 12);
		return *this;
	}

	Path &curve(int in_control_dx, int in_control_dy, int in_anchor_dx, int in_anchor_dy) {
		records.bits(2, 2).bits(10, 4);
		records.signed_bits(in_control_dx, 12).signed_bits(in_control_dy, 12).signed_bits(in_anchor_dx, 12).signed_bits(in_anchor_dy, 12);
		return *this;
	}

	// A clockwise square, 100 pixels wide, from the point it is at.
	Path &square(int in_x_arg, int in_y_arg, int in_size_arg, int in_fill_1) {
		return change(true, in_x_arg, in_y_arg, -1, in_fill_1, -1).line(in_size_arg, 0).line(0, in_size_arg).line(-in_size_arg, 0).line(0, -in_size_arg);
	}

	// A move to a point 2^30 twips away, which no stage needs.
	Path &far_move() {
		records.bits(0, 1).bits(1, 5).bits(31, 5).signed_bits(1 << 30, 31).signed_bits(0, 31);
		return *this;
	}

	const Bytes &get() const { return records; }
};

// DefineShape with two fills (red, green) and one line (blue, 2 pixels).
Bytes shape_tag(int in_id_arg, const Path &in_path) {
	Bytes body;
	body.u16(in_id_arg).rect(0, 4000, 0, 4000);
	body.u8(2).u8(0).rgb(255, 0, 0).u8(0).rgb(0, 255, 0);
	body.u8(1).u16(40).rgb(0, 0, 255);
	body.bits(2, 4).bits(1, 4).append(in_path.get());
	body.bits(0, 6);
	Bytes tag;
	return tag.tag(2, body);
}

Bytes place_tag(int in_depth, int in_character, int in_x_arg) {
	Bytes body;
	body.u8(0x02 | 0x04).u16(in_depth).u16(in_character).matrix(in_x_arg * 20, 0);
	Bytes tag;
	return tag.tag(26, body);
}

Bytes move_tag(int in_depth, int in_x_arg) {
	Bytes body;
	body.u8(0x01 | 0x04).u16(in_depth).matrix(in_x_arg * 20, 0);
	Bytes tag;
	return tag.tag(26, body);
}

Bytes remove_tag(int in_depth) {
	Bytes body;
	body.u16(in_depth);
	Bytes tag;
	return tag.tag(28, body);
}

Bytes show_frame_tag() {
	Bytes tag;
	return tag.tag(1, Bytes());
}

// A sprite of the frames in in_frames, each a list of tags that ends in a ShowFrame.
Bytes sprite_tag(int in_id_arg, int in_frame_count_arg, const Bytes &in_tags) {
	Bytes body;
	body.u16(in_id_arg).u16(in_frame_count_arg).append(in_tags).u16(0);
	Bytes tag;
	return tag.tag(39, body);
}

// The whole file. The stage is 200 by 100 pixels at 12 frames a second.
Vector<uint8_t> file(const Bytes &in_tags, bool in_compressed = false) {
	Bytes body;
	body.rect(0, 4000, 0, 2000).u16(12 * 256).u16(1).append(in_tags).u16(0);
	const Vector<uint8_t> raw = body.bytes();

	Vector<uint8_t> packed;
	if (in_compressed) {
		packed.resize(Compression::get_max_compressed_buffer_size(raw.size(), Compression::MODE_DEFLATE));
		packed.resize(Compression::compress(packed.ptrw(), raw.ptr(), raw.size(), Compression::MODE_DEFLATE));
	}
	Bytes head;
	head.u8(in_compressed ? 'C' : 'F').u8('W').u8('S').u8(10).u32(8 + raw.size());
	Vector<uint8_t> result = head.bytes();
	result.append_array(in_compressed ? packed : raw);
	return result;
}

Ref<SwfMovie> load(const Vector<uint8_t> &in_bytes_arg) {
	Ref<SwfMovie> movie;
	movie.instantiate();
	CHECK(movie->load_bytes(in_bytes_arg) == OK);
	return movie;
}

real_t area(const SwfFill &in_fill) {
	real_t total = 0.0;
	for (int i = 0; i + 2 < in_fill.indices.size(); i += 3) {
		const Point2 a = in_fill.points[in_fill.indices[i]];
		const Point2 b = in_fill.points[in_fill.indices[i + 1]];
		const Point2 c = in_fill.points[in_fill.indices[i + 2]];
		total += Math::abs((b - a).cross(c - a)) / 2.0;
	}
	return total;
}

// A movie of three frames: a square placed, moved, then removed.
Ref<SwfMovie> three_frame_movie() {
	Bytes tags;
	tags.append(shape_tag(1, Path().square(0, 0, 2000, 1)));
	tags.append(place_tag(1, 1, 10)).append(show_frame_tag());
	tags.append(move_tag(1, 20)).append(show_frame_tag());
	tags.append(remove_tag(1)).append(show_frame_tag());
	return load(file(tags));
}

TEST_CASE("[SwfMovie] The header gives the stage, the frame rate and the background") {
	Bytes tags;
	Bytes background;
	background.rgb(255, 0, 0);
	tags.tag(9, background).append(show_frame_tag()).append(show_frame_tag());
	const Ref<SwfMovie> movie = load(file(tags));
	CHECK(movie->get_stage_rect() == Rect2(0, 0, 200, 100));
	CHECK(movie->get_frame_rate() == doctest::Approx(12.0));
	CHECK(movie->get_frame_count() == 2);
	CHECK(movie->get_background_color() == Color(1, 0, 0));
}

TEST_CASE("[SwfMovie] A compressed file loads like a plain one") {
	Bytes tags;
	tags.append(shape_tag(1, Path().square(0, 0, 2000, 1))).append(place_tag(1, 1, 0)).append(show_frame_tag());
	const Ref<SwfMovie> plain = load(file(tags));
	const Ref<SwfMovie> packed = load(file(tags, true));
	CHECK(packed->get_frame_count() == plain->get_frame_count());
	CHECK(packed->get_data().shapes.size() == 1);
	CHECK(area(packed->get_data().shapes[1].fills[0]) == doctest::Approx(10000.0));
}

TEST_CASE("[SwfMovie] A square fills its own area") {
	const Ref<SwfMovie> movie = load(file(shape_tag(1, Path().square(0, 0, 2000, 1))));
	const SwfShape &shape = movie->get_data().shapes[1];
	REQUIRE(shape.fills.size() == 1);
	CHECK(shape.fills[0].color == Color(1, 0, 0));
	CHECK(area(shape.fills[0]) == doctest::Approx(10000.0));
	CHECK(shape.strokes.is_empty());
}

TEST_CASE("[SwfMovie] The left side fill covers the same area") {
	// The square runs the other way, so its inside is on the left of every edge.
	Path path;
	path.change(true, 0, 0, 2, -1, -1).line(0, 2000).line(2000, 0).line(0, -2000).line(-2000, 0);
	const Ref<SwfMovie> movie = load(file(shape_tag(1, path)));
	const SwfShape &shape = movie->get_data().shapes[1];
	REQUIRE(shape.fills.size() == 1);
	CHECK(shape.fills[0].color == Color(0, 1, 0));
	CHECK(area(shape.fills[0]) == doctest::Approx(10000.0));
}

TEST_CASE("[SwfMovie] An outline wound the other way cuts a hole") {
	Path path;
	path.square(0, 0, 2000, 1);
	path.change(true, 500, 500, -1, 1, -1).line(0, 1000).line(1000, 0).line(0, -1000).line(-1000, 0);
	const Ref<SwfMovie> movie = load(file(shape_tag(1, path)));
	const SwfShape &shape = movie->get_data().shapes[1];
	REQUIRE(shape.fills.size() == 1);
	CHECK(area(shape.fills[0]) == doctest::Approx(7500.0));
}

TEST_CASE("[SwfMovie] A curved edge bulges past its chord") {
	// A chord of 100 pixels and a curve that peaks 50 pixels above it.
	Path path;
	path.change(true, 0, 0, -1, 1, -1).line(2000, 0).curve(-1000, 2000, -1000, -2000);
	const Ref<SwfMovie> movie = load(file(shape_tag(1, path)));
	const SwfShape &shape = movie->get_data().shapes[1];
	REQUIRE(shape.fills.size() == 1);
	// A parabola segment is two thirds of its box. Eight pieces are a little under it.
	CHECK(area(shape.fills[0]) == doctest::Approx(3333.3).epsilon(0.02));
}

TEST_CASE("[SwfMovie] Fills draw in the order of their styles") {
	Path path;
	path.square(0, 0, 2000, 2);
	path.square(100, 100, 500, 1);
	const Ref<SwfMovie> movie = load(file(shape_tag(1, path)));
	const SwfShape &shape = movie->get_data().shapes[1];
	REQUIRE(shape.fills.size() == 2);
	CHECK(shape.fills[0].color == Color(1, 0, 0));
	CHECK(shape.fills[1].color == Color(0, 1, 0));
}

TEST_CASE("[SwfMovie] Separate pieces of one style all fill, whichever side they name") {
	// The second square runs the other way and names the fill on its left.
	Path path;
	path.square(0, 0, 2000, 1);
	path.change(true, 3000, 0, 1, 0, -1).line(0, 1000).line(1000, 0).line(0, -1000).line(-1000, 0);
	const Ref<SwfMovie> movie = load(file(shape_tag(1, path)));
	const SwfShape &shape = movie->get_data().shapes[1];
	REQUIRE(shape.fills.size() == 1);
	CHECK(area(shape.fills[0]) == doctest::Approx(12500.0));
}

TEST_CASE("[SwfMovie] The same fill on both sides of an edge draws nothing") {
	Path path;
	path.change(true, 0, 0, 1, 1, -1).line(2000, 0).line(0, 2000).line(-2000, 0).line(0, -2000);
	const Ref<SwfMovie> movie = load(file(shape_tag(1, path)));
	CHECK(movie->get_data().shapes[1].fills.is_empty());
}

TEST_CASE("[SwfMovie] A point too far out is refused") {
	Ref<SwfMovie> movie;
	movie.instantiate();
	CHECK(movie->load_bytes(file(shape_tag(1, Path().far_move().line(2000, 0)))) == ERR_FILE_CORRUPT);
}

TEST_CASE("[SwfMovie] A file of empty frames stops at a limit") {
	Bytes tags;
	for (int i = 0; i <= (1 << 20); i++) {
		tags.u16(1 << 6);
	}
	Ref<SwfMovie> movie;
	movie.instantiate();
	CHECK(movie->load_bytes(file(tags)) == ERR_FILE_CORRUPT);
}

TEST_CASE("[SwfMovie] A line style makes a stroke along the path") {
	Path path;
	path.change(true, 0, 0, -1, -1, 1).line(2000, 0).line(0, 2000);
	const Ref<SwfMovie> movie = load(file(shape_tag(1, path)));
	const SwfShape &shape = movie->get_data().shapes[1];
	CHECK(shape.fills.is_empty());
	REQUIRE(shape.strokes.size() == 1);
	CHECK(shape.strokes[0].color == Color(0, 0, 1));
	CHECK(shape.strokes[0].width == doctest::Approx(2.0));
	REQUIRE(shape.strokes[0].points.size() == 3);
	CHECK(shape.strokes[0].points[2] == Point2(100, 100));
}

TEST_CASE("[SwfMovie] Place, move and remove build a display list for each frame") {
	const Ref<SwfMovie> movie = three_frame_movie();
	const SwfTimeline &root = movie->get_data().root;
	REQUIRE(root.frames.size() == 3);
	REQUIRE(root.frames[0].size() == 1);
	CHECK(root.frames[0][0].character == 1);
	CHECK(root.frames[0][0].transform.get_origin() == Point2(10, 0));
	REQUIRE(root.frames[1].size() == 1);
	CHECK(root.frames[1][0].transform.get_origin() == Point2(20, 0));
	CHECK(root.frames[1][0].since == 0);
	CHECK(root.frames[2].is_empty());
}

TEST_CASE("[SwfMovie] A new character on a depth starts its own count of frames") {
	Bytes replace;
	replace.u8(0x02 | 0x01).u16(1).u16(2);
	Bytes tags;
	tags.append(shape_tag(1, Path().square(0, 0, 2000, 1))).append(shape_tag(2, Path().square(0, 0, 1000, 1)));
	tags.append(place_tag(1, 1, 0)).append(show_frame_tag());
	tags.tag(26, replace).append(show_frame_tag());
	const Ref<SwfMovie> movie = load(file(tags));
	const SwfTimeline &root = movie->get_data().root;
	REQUIRE(root.frames.size() == 2);
	CHECK(root.frames[1][0].character == 2);
	CHECK(root.frames[1][0].since == 1);
}

TEST_CASE("[SwfMovie] A clip layer is marked as a mask") {
	Bytes body;
	body.u8(0x02 | 0x40).u16(1).u16(1).u16(5);
	Bytes tags;
	tags.append(shape_tag(1, Path().square(0, 0, 2000, 1))).tag(26, body).append(show_frame_tag());
	const Ref<SwfMovie> movie = load(file(tags));
	const SwfTimeline &root = movie->get_data().root;
	REQUIRE(root.frames[0].size() == 1);
	CHECK(root.frames[0][0].is_mask);
}

TEST_CASE("[SwfMovie] A colour transform on a placed object is read") {
	Bytes body;
	body.u8(0x02 | 0x08).u16(1).u16(1);
	// Multiply only, 10 bits a channel, 128 is one half.
	body.bits(0, 1).bits(1, 1).bits(10, 4);
	body.signed_bits(128, 10).signed_bits(128, 10).signed_bits(128, 10).signed_bits(128, 10);
	Bytes tags;
	tags.append(shape_tag(1, Path().square(0, 0, 2000, 1))).tag(26, body).append(show_frame_tag());
	const Ref<SwfMovie> movie = load(file(tags));
	const SwfItem &item = movie->get_data().root.frames[0][0];
	CHECK(item.color.mult.is_equal_approx(Color(0.5, 0.5, 0.5, 0.5)));
	CHECK(item.color.add == Color(0, 0, 0, 0));
}

TEST_CASE("[SwfMovie] A clip has frames of its own") {
	Bytes clip_tags;
	clip_tags.append(place_tag(1, 1, 0)).append(show_frame_tag());
	clip_tags.append(move_tag(1, 30)).append(show_frame_tag());
	Bytes tags;
	tags.append(shape_tag(1, Path().square(0, 0, 2000, 1)));
	tags.append(sprite_tag(2, 2, clip_tags));
	tags.append(place_tag(1, 2, 0)).append(show_frame_tag());
	const Ref<SwfMovie> movie = load(file(tags));
	const SwfData &data = movie->get_data();
	CHECK(data.root.frames.size() == 1);
	REQUIRE(data.sprites.has(2));
	const SwfTimeline &clip = data.sprites[2];
	REQUIRE(clip.frames.size() == 2);
	CHECK(clip.frames[1][0].transform.get_origin() == Point2(30, 0));
}

TEST_CASE("[SwfMovie] A clip inside a clip is refused") {
	Bytes inner;
	inner.append(sprite_tag(3, 1, show_frame_tag())).append(show_frame_tag());
	Bytes tags;
	tags.append(sprite_tag(2, 1, inner));
	Ref<SwfMovie> movie;
	movie.instantiate();
	CHECK(movie->load_bytes(file(tags)) == ERR_FILE_CORRUPT);
}

TEST_CASE("[SwfMovie] A file that cannot load returns why, and keeps the movie") {
	const Ref<SwfMovie> movie = three_frame_movie();
	CHECK(movie->load_bytes(Vector<uint8_t>()) == ERR_FILE_CORRUPT);
	CHECK(movie->load_bytes(String("PNG not a movie").to_utf8_buffer()) == ERR_FILE_UNRECOGNIZED);

	Vector<uint8_t> zlma = file(show_frame_tag());
	zlma.write[0] = 'Z';
	CHECK(movie->load_bytes(zlma) == ERR_UNAVAILABLE);

	Vector<uint8_t> cut = file(shape_tag(1, Path().square(0, 0, 2000, 1)));
	cut.resize(cut.size() - 12);
	CHECK(movie->load_bytes(cut) == ERR_FILE_CORRUPT);

	Vector<uint8_t> huge = file(show_frame_tag());
	huge.write[7] = 0x7f;
	CHECK(movie->load_bytes(huge) == ERR_FILE_CORRUPT);

	CHECK(movie->get_frame_count() == 3);
}

TEST_CASE("[SwfMovie] Packed bytes that do not inflate are refused") {
	Vector<uint8_t> bad = file(show_frame_tag(), true);
	for (int i = 8; i < bad.size(); i++) {
		bad.write[i] = 0x55;
	}
	Ref<SwfMovie> movie;
	movie.instantiate();
	MUTE_ERROR_PRINTING
	const Error err = movie->load_bytes(bad);
	UNMUTE_ERROR_PRINTING
	CHECK(err == ERR_FILE_CORRUPT);
}

TEST_CASE("[SwfTimeline] A looping timeline wraps and a stopped one keeps counting") {
	SwfTimeline timeline;
	timeline.frames.resize(3);
	int frame = 0;
	CHECK(timeline.resolve(4, true, frame) == 1);
	CHECK(frame == 1);
	CHECK(timeline.resolve(5, false, frame) == 5);
	CHECK(frame == 2);
	CHECK(timeline.resolve(1, false, frame) == 1);
	CHECK(frame == 1);
	CHECK(timeline.resolve(-4, true, frame) == 0);

	SwfTimeline single;
	single.frames.resize(1);
	CHECK(single.resolve(7, true, frame) == 7);
	CHECK(frame == 0);
}

TEST_CASE("[SwfColorTransform] A child inside a parent combines both") {
	SwfColorTransform parent;
	parent.mult = Color(0.5, 0.5, 0.5, 1);
	parent.add = Color(0.1, 0.1, 0.1, 0);
	SwfColorTransform child;
	child.mult = Color(0.5, 0.5, 0.5, 1);
	child.add = Color(0.2, 0.2, 0.2, 0);
	const SwfColorTransform both = parent.then(child);
	CHECK(both.mult.is_equal_approx(Color(0.25, 0.25, 0.25, 1)));
	CHECK(both.add.is_equal_approx(Color(0.2, 0.2, 0.2, 0)));
	CHECK(both.apply(Color(1, 1, 1, 1)).is_equal_approx(Color(0.45, 0.45, 0.45, 1)));
	CHECK(both.apply(Color(1, 1, 1, 1) * 10).is_equal_approx(Color(1, 1, 1, 1)));
}

struct Held {
	SwfPlayer2D *player = heap_new(SwfPlayer2D);

	Held() { Stage::get_singleton()->get_root()->add_child(player); }
	~Held() { heap_delete(player); }
};

TEST_CASE("[Stage][SwfPlayer2D] Seek moves the playhead and stays inside the movie") {
	Held held;
	held.player->set_movie(three_frame_movie());
	held.player->seek(2);
	CHECK(held.player->get_frame() == 2);
	held.player->seek(99);
	CHECK(held.player->get_frame() == 2);
	held.player->seek(-3);
	CHECK(held.player->get_frame() == 0);
}

TEST_CASE("[Stage][SwfPlayer2D] A looping movie wraps round") {
	Held held;
	held.player->set_movie(three_frame_movie());
	held.player->advance(0.25);
	CHECK(held.player->get_frame() == 0);
	held.player->advance(1.0 / 12.0);
	CHECK(held.player->get_frame() == 1);
}

TEST_CASE("[Stage][SwfPlayer2D] A movie that does not loop stops on its last frame and says so once") {
	Held held;
	held.player->set_movie(three_frame_movie());
	held.player->set_looping(false);
	SIGNAL_WATCH(held.player, "finished");
	held.player->advance(1.0);
	held.player->advance(1.0);
	CHECK(held.player->get_frame() == 2);
	Array once = { {} };
	SIGNAL_CHECK("finished", once);
	SIGNAL_UNWATCH(held.player, "finished");

	held.player->play();
	CHECK(held.player->get_frame() == 0);
}

TEST_CASE("[Stage][SwfPlayer2D] Stop pauses and rewinds, and the frame follows the speed") {
	Held held;
	held.player->set_movie(three_frame_movie());
	held.player->set_speed_scale(2.0);
	held.player->advance(1.0 / 12.0);
	CHECK(held.player->get_frame() == 2);
	held.player->stop();
	CHECK(held.player->get_frame() == 0);
	CHECK_FALSE(held.player->is_playing());
	held.player->set_playing(true);
	CHECK(held.player->is_playing());
}

TEST_CASE("[Stage][SwfPlayer2D] A player with no movie does nothing") {
	Held held;
	held.player->advance(1.0);
	held.player->seek(3);
	CHECK(held.player->get_frame() == 0);
}

TEST_CASE("[Stage][SwfPlayer2D] Time passes with the stage") {
	Held held;
	held.player->set_movie(three_frame_movie());
	Stage::get_singleton()->process(1.0 / 12.0);
	CHECK(held.player->get_frame() == 1);
	held.player->pause();
	Stage::get_singleton()->process(1.0);
	CHECK(held.player->get_frame() == 1);
}

TEST_CASE("[Stage][SwfPlayer2D] A redraw draws the frame") {
	Held held;
	held.player->set_movie(three_frame_movie());
	held.player->queue_redraw();
	MessageQueue::get_singleton()->flush();
	held.player->seek(2);
	MessageQueue::get_singleton()->flush();
}

TEST_CASE("[ResourceFormatLoaderSwf] A .swf file loads as a movie") {
	Ref<ResourceFormatLoaderSwf> loader;
	loader.instantiate();
	CHECK(loader->get_resource_type("res://a.swf") == "SwfMovie");
	CHECK(loader->get_resource_type("res://a.png").is_empty());
	CHECK(loader->handles_type("SwfMovie"));

	Bytes tags;
	tags.append(show_frame_tag());
	const String path = TestUtils::get_temp_path("loader.swf");
	{
		Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE);
		REQUIRE(f.is_valid());
		f->store_buffer(file(tags));
	}
	Error err = ERR_BUG;
	const Ref<SwfMovie> movie = loader->load(path, path, &err);
	CHECK(err == OK);
	REQUIRE(movie.is_valid());
	CHECK(movie->get_frame_count() == 1);
}

} // namespace TestSwf
