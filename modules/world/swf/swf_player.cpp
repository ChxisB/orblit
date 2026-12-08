/**************************************************************************/
/*  swf_player.cpp                                                        */

#include "swf_player.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "systems/rendering/rendering_system.h"

namespace {

// Items drawn in one redraw, so a file whose clips hold each other cannot stall the game.
constexpr int MAX_DRAWN_ITEMS = 200000;
constexpr int MAX_NESTING = 32;

struct Pass {
	RID canvas_item;
	const SwfData &data;
	int budget = MAX_DRAWN_ITEMS;
	int depth = 0;
};

struct Pose {
	Transform2D transform;
	SwfColorTransform color;
};

void draw_shape(const Pass &in_pass, const SwfShape &in_shape, const Pose &in_pose) {
	RenderingSystem *rs = RenderingSystem::get_singleton();
	rs->canvas_item_add_set_transform(in_pass.canvas_item, in_pose.transform);
	for (const SwfFill &fill : in_shape.fills) {
		const Color color = in_pose.color.apply(fill.color);
		if (color.a > 0.0) {
			rs->canvas_item_add_triangle_array(in_pass.canvas_item, fill.indices, fill.points, { color });
		}
	}
	for (const SwfStroke &stroke : in_shape.strokes) {
		const Color color = in_pose.color.apply(stroke.color);
		if (color.a > 0.0) {
			rs->canvas_item_add_polyline(in_pass.canvas_item, stroke.points, { color }, stroke.width);
		}
	}
}

void draw_frame(Pass &out_pass, const Vector<SwfItem> &in_items, int in_ticks, const Pose &in_pose) {
	for (const SwfItem &item : in_items) {
		// shortcut: a clip layer is skipped and what it covers draws whole, until a clip rect is worth it.
		if (item.is_mask || out_pass.budget-- <= 0) {
			continue;
		}
		const Pose pose = { in_pose.transform * item.transform, in_pose.color.then(item.color) };
		if (const SwfShape *shape = out_pass.data.shapes.getptr(item.character)) {
			draw_shape(out_pass, *shape, pose);
		} else if (const SwfTimeline *sprite = out_pass.data.sprites.getptr(item.character)) {
			if (out_pass.depth < MAX_NESTING) {
				int frame = 0;
				const int ticks = sprite->resolve(in_ticks - item.since, true, frame);
				out_pass.depth++;
				draw_frame(out_pass, sprite->frames[frame], ticks, pose);
				out_pass.depth--;
			}
		}
	}
}

} // namespace

void SwfPlayer2D::_movie_changed() {
	queue_redraw();
}

void SwfPlayer2D::_sync_processing() {
	set_internal_frame_enabled(playing && movie.is_valid() && !Engine::get_singleton()->is_editor_hint());
}

void SwfPlayer2D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_INTERNAL_FRAME: {
			advance(get_frame_delta());
		} break;

		case NOTIFICATION_DRAW: {
			if (movie.is_null() || movie->get_frame_count() == 0) {
				return;
			}
			const SwfData &swf = movie->get_data();
			int frame = 0;
			const int ticks = swf.root.resolve(int(position), looping, frame);
			Pass pass{ get_canvas_item(), swf };
			draw_frame(pass, swf.root.frames[frame], ticks, Pose());
		} break;
	}
}

#ifdef DEBUG_ENABLED
Rect2 SwfPlayer2D::_edit_get_rect() const {
	return movie.is_valid() ? movie->get_stage_rect() : Rect2();
}

bool SwfPlayer2D::_edit_use_rect() const {
	return movie.is_valid();
}
#endif // DEBUG_ENABLED

void SwfPlayer2D::set_movie(const Ref<SwfMovie> &in_movie) {
	if (movie == in_movie) {
		return;
	}
	if (movie.is_valid()) {
		movie->disconnect_changed(member_callable(this, &SwfPlayer2D::_movie_changed));
	}
	movie = in_movie;
	if (movie.is_valid()) {
		movie->connect_changed(member_callable(this, &SwfPlayer2D::_movie_changed));
	}
	position = 0.0;
	finished = false;
	_sync_processing();
	queue_redraw();
}

void SwfPlayer2D::set_playing(bool in_playing) {
	if (in_playing) {
		play();
	} else {
		pause();
	}
}

void SwfPlayer2D::play() {
	if (finished && !looping) {
		seek(0);
	}
	playing = true;
	_sync_processing();
}

void SwfPlayer2D::pause() {
	playing = false;
	_sync_processing();
}

void SwfPlayer2D::stop() {
	pause();
	seek(0);
}

void SwfPlayer2D::seek(int in_frame_arg) {
	const int last = movie.is_valid() ? MAX(movie->get_frame_count() - 1, 0) : 0;
	position = CLAMP(in_frame_arg, 0, last);
	finished = false;
	queue_redraw();
}

int SwfPlayer2D::get_frame() const {
	if (movie.is_null() || movie->get_frame_count() == 0) {
		return 0;
	}
	int frame = 0;
	(void)movie->get_data().root.resolve(int(position), looping, frame); // Only the frame is needed.
	return frame;
}

void SwfPlayer2D::advance(double in_seconds) {
	if (movie.is_null() || movie->get_frame_count() == 0) {
		return;
	}
	position = MAX(position + in_seconds * movie->get_frame_rate() * speed_scale, 0.0);
	if (!looping && !finished && int(position) >= movie->get_frame_count() - 1) {
		finished = true;
		emit_signal("finished");
	}
	queue_redraw();
}

void SwfPlayer2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_movie", "movie"), &SwfPlayer2D::set_movie);
	ClassRegistry::bind_method(D_METHOD("get_movie"), &SwfPlayer2D::get_movie);
	ClassRegistry::bind_method(D_METHOD("set_playing", "playing"), &SwfPlayer2D::set_playing);
	ClassRegistry::bind_method(D_METHOD("is_playing"), &SwfPlayer2D::is_playing);
	ClassRegistry::bind_method(D_METHOD("set_looping", "looping"), &SwfPlayer2D::set_looping);
	ClassRegistry::bind_method(D_METHOD("is_looping"), &SwfPlayer2D::is_looping);
	ClassRegistry::bind_method(D_METHOD("set_speed_scale", "speed_scale"), &SwfPlayer2D::set_speed_scale);
	ClassRegistry::bind_method(D_METHOD("get_speed_scale"), &SwfPlayer2D::get_speed_scale);
	ClassRegistry::bind_method(D_METHOD("play"), &SwfPlayer2D::play);
	ClassRegistry::bind_method(D_METHOD("pause"), &SwfPlayer2D::pause);
	ClassRegistry::bind_method(D_METHOD("stop"), &SwfPlayer2D::stop);
	ClassRegistry::bind_method(D_METHOD("seek", "frame"), &SwfPlayer2D::seek);
	ClassRegistry::bind_method(D_METHOD("advance", "seconds"), &SwfPlayer2D::advance);
	ClassRegistry::bind_method(D_METHOD("get_frame"), &SwfPlayer2D::get_frame);

	ADD_SIGNAL(MethodInfo("finished"));

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "movie", PROPERTY_HINT_RESOURCE_TYPE, SwfMovie::get_static_class_name()), "set_movie", "get_movie");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "playing"), "set_playing", "is_playing");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "looping"), "set_looping", "is_looping");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "speed_scale", PROPERTY_HINT_RANGE, "0,8,0.01,or_greater"), "set_speed_scale", "get_speed_scale");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "frame", PROPERTY_HINT_RANGE, "0,1,1,or_greater", PROPERTY_USAGE_EDITOR), "seek", "get_frame");
	ADD_PROPERTY_DEFAULT("playing", true);
	ADD_PROPERTY_DEFAULT("looping", true);
	ADD_PROPERTY_DEFAULT("speed_scale", 1.0);
}
