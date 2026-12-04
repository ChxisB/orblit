/**************************************************************************/
/*  sprite_planar.cpp                                                         */

#include "sprite_planar.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/stage/viewport.h"
#include "systems/display/accessibility_system.h"

#ifdef DEBUG_ENABLED
Dictionary Sprite2D::_edit_get_state() const {
	Dictionary state = Entity2D::_edit_get_state();
	state["offset"] = offset;
	state["region_rect"] = region_rect;
	return state;
}

void Sprite2D::_edit_set_state(const Dictionary &in_state_arg) {
	Entity2D::_edit_set_state(in_state_arg);
	set_offset(in_state_arg["offset"]);
	set_region_rect(in_state_arg["region_rect"]);
}

void Sprite2D::_edit_set_pivot(const Point2 &in_pivot) {
	set_offset(get_offset() - in_pivot);
	set_position(get_transform().xform(in_pivot));
}

Point2 Sprite2D::_edit_get_pivot() const {
	return Vector2();
}

bool Sprite2D::_edit_use_pivot() const {
	return true;
}

void Sprite2D::_edit_set_rect(const Rect2 &in_rect_arg) {
	if (texture.is_null()) {
		return;
	}
	if (!region_enabled || hframes > 1 || vframes > 1 || !dragging_to_resize_rect) {
		Entity2D::_edit_set_rect(in_rect_arg);
		return;
	}
	Point2 delta = in_rect_arg.position - (centered ? _get_rect_offset(in_rect_arg.size) : Vector2());
	set_region_rect(Rect2(region_rect.position, in_rect_arg.size));
	set_position(get_position() + get_transform().basis_xform(delta));
}

bool Sprite2D::_edit_is_selected_on_click(const Point2 &in_point, double in_tolerance) const {
	return is_pixel_opaque(in_point);
}

Rect2 Sprite2D::_edit_get_rect() const {
	return get_rect();
}

bool Sprite2D::_edit_use_rect() const {
	return texture.is_valid();
}
#endif // DEBUG_ENABLED

Rect2 Sprite2D::get_anchorable_rect() const {
	return get_rect();
}

void Sprite2D::_get_rects(Rect2 &out_src_rect, Rect2 &out_dst_rect, bool &out_filter_clip_enabled) const {
	Rect2 base_rect;

	if (region_enabled) {
		out_filter_clip_enabled = region_filter_clip_enabled;
		base_rect = region_rect;
	} else {
		out_filter_clip_enabled = false;
		base_rect = Rect2(0, 0, texture->get_width(), texture->get_height());
	}

	Size2 frame_size = base_rect.size / Size2(hframes, vframes);
	Point2 frame_offset = Point2(frame % hframes, frame / hframes);
	frame_offset *= frame_size;

	out_src_rect.size = frame_size;
	out_src_rect.position = base_rect.position + frame_offset;

	Point2 dest_offset = offset;
	if (centered) {
		dest_offset -= frame_size / 2;
	}

	if (get_viewport() && get_viewport()->is_snap_2d_transforms_to_pixel_enabled()) {
		dest_offset = (dest_offset + Point2(0.5, 0.5)).floor();
	}

	out_dst_rect = Rect2(dest_offset, frame_size);

	if (hflip) {
		out_dst_rect.size.x = -out_dst_rect.size.x;
	}
	if (vflip) {
		out_dst_rect.size.y = -out_dst_rect.size.y;
	}
}

Point2 Sprite2D::_get_rect_offset(const Size2i &in_size_arg) const {
	Point2 ofs = offset;
	if (centered) {
		ofs -= Size2(in_size_arg) / 2;
	}

	if (get_viewport() && get_viewport()->is_snap_2d_transforms_to_pixel_enabled()) {
		ofs = (ofs + Point2(0.5, 0.5)).floor();
	}

	return ofs;
}

void Sprite2D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			RID ae = get_accessibility_element();
			RETURN_IF(ae.is_null());

			Rect2 dst_rect = get_rect();

			AccessibilitySystem::get_singleton()->update_set_role(ae, AccessibilitySystemEnums::AccessibilityRole::ROLE_IMAGE);
			AccessibilitySystem::get_singleton()->update_set_transform(ae, get_transform());
			AccessibilitySystem::get_singleton()->update_set_bounds(ae, dst_rect);
		} break;

		case NOTIFICATION_DRAW: {
			if (texture.is_null()) {
				return;
			}

			RID ci = get_canvas_item();

			Rect2 src_rect, dst_rect;
			bool filter_clip_enabled;
			_get_rects(src_rect, dst_rect, filter_clip_enabled);

			texture->draw_rect_region(ci, dst_rect, src_rect, Color(1, 1, 1), false, filter_clip_enabled);
		} break;
	}
}

void Sprite2D::set_texture(const Ref<Texture2D> &in_texture) {
	if (in_texture == texture) {
		return;
	}

	if (texture.is_valid()) {
		texture->disconnect_changed(member_callable(this, &Sprite2D::_texture_changed));
	}

	texture = in_texture;

	if (texture.is_valid()) {
		texture->connect_changed(member_callable(this, &Sprite2D::_texture_changed));
	}

	queue_redraw();
	emit_signal(SCENE_NAME(texture_changed));
	item_rect_changed();
}

Ref<Texture2D> Sprite2D::get_texture() const {
	return texture;
}

void Sprite2D::set_centered(bool in_center) {
	if (centered == in_center) {
		return;
	}

	centered = in_center;
	queue_redraw();
	item_rect_changed();
}

bool Sprite2D::is_centered() const {
	return centered;
}

void Sprite2D::set_offset(const Point2 &in_offset_arg) {
	if (offset == in_offset_arg) {
		return;
	}

	offset = in_offset_arg;
	queue_redraw();
	item_rect_changed();
}

Point2 Sprite2D::get_offset() const {
	return offset;
}

void Sprite2D::set_flip_h(bool in_flip) {
	if (hflip == in_flip) {
		return;
	}

	hflip = in_flip;
	queue_redraw();
}

bool Sprite2D::is_flipped_h() const {
	return hflip;
}

void Sprite2D::set_flip_v(bool in_flip) {
	if (vflip == in_flip) {
		return;
	}

	vflip = in_flip;
	queue_redraw();
}

bool Sprite2D::is_flipped_v() const {
	return vflip;
}

void Sprite2D::set_region_enabled(bool in_region_enabled) {
	if (region_enabled == in_region_enabled) {
		return;
	}

	region_enabled = in_region_enabled;
	_emit_region_rect_enabled();
	queue_redraw();
}

bool Sprite2D::is_region_enabled() const {
	return region_enabled;
}

void Sprite2D::set_region_rect(const Rect2 &in_region_rect) {
	if (region_rect == in_region_rect) {
		return;
	}

	region_rect = in_region_rect;

	if (region_enabled) {
		item_rect_changed();
	}
}

Rect2 Sprite2D::get_region_rect() const {
	return region_rect;
}

void Sprite2D::set_region_filter_clip_enabled(bool in_region_filter_clip_enabled) {
	if (region_filter_clip_enabled == in_region_filter_clip_enabled) {
		return;
	}

	region_filter_clip_enabled = in_region_filter_clip_enabled;
	queue_redraw();
}

bool Sprite2D::is_region_filter_clip_enabled() const {
	return region_filter_clip_enabled;
}

void Sprite2D::set_frame(int in_frame_arg) {
	RETURN_IF_BAD_INDEX(in_frame_arg, vframes * hframes);

	if (frame == in_frame_arg) {
		return;
	}

	frame = in_frame_arg;
	item_rect_changed();
	emit_signal(SCENE_NAME(frame_changed));
}

int Sprite2D::get_frame() const {
	return frame;
}

void Sprite2D::set_frame_coords(const Vector2i &in_coord) {
	RETURN_IF_BAD_INDEX(in_coord.x, hframes);
	RETURN_IF_BAD_INDEX(in_coord.y, vframes);

	set_frame(in_coord.y * hframes + in_coord.x);
}

Vector2i Sprite2D::get_frame_coords() const {
	return Vector2i(frame % hframes, frame / hframes);
}

void Sprite2D::set_vframes(int in_amount) {
	RETURN_IF_MSG(in_amount < 1, "Amount of vframes cannot be smaller than 1.");

	if (vframes == in_amount) {
		return;
	}

	vframes = in_amount;
	if (frame >= vframes * hframes) {
		frame = 0;
	}
	_emit_region_rect_enabled();
	queue_redraw();
	item_rect_changed();
	notify_property_list_changed();
}

int Sprite2D::get_vframes() const {
	return vframes;
}

void Sprite2D::set_hframes(int in_amount) {
	RETURN_IF_MSG(in_amount < 1, "Amount of hframes cannot be smaller than 1.");

	if (hframes == in_amount) {
		return;
	}

	if (vframes > 1) {
		// Adjust the frame to fit new sheet dimensions.
		int original_column = frame % hframes;
		if (original_column >= in_amount) {
			// Frame's column was dropped, reset.
			frame = 0;
		} else {
			int original_row = frame / hframes;
			frame = original_row * in_amount + original_column;
		}
	}
	hframes = in_amount;
	if (frame >= vframes * hframes) {
		frame = 0;
	}
	_emit_region_rect_enabled();
	queue_redraw();
	item_rect_changed();
	notify_property_list_changed();
}

int Sprite2D::get_hframes() const {
	return hframes;
}

bool Sprite2D::is_pixel_opaque(const Point2 &in_point) const {
	if (texture.is_null()) {
		return false;
	}

	if (texture->get_size().width == 0 || texture->get_size().height == 0) {
		return false;
	}

	Rect2 src_rect, dst_rect;
	bool filter_clip_enabled;
	_get_rects(src_rect, dst_rect, filter_clip_enabled);
	dst_rect.size = dst_rect.size.abs();

	if (!dst_rect.has_point(in_point)) {
		return false;
	}

	Vector2 q = (in_point - dst_rect.position) / dst_rect.size;
	if (hflip) {
		q.x = 1.0f - q.x;
	}
	if (vflip) {
		q.y = 1.0f - q.y;
	}
	q = q * src_rect.size + src_rect.position;
	TextureRepeat repeat_mode = get_texture_repeat_in_tree();
	bool is_repeat = repeat_mode == TEXTURE_REPEAT_ENABLED || repeat_mode == TEXTURE_REPEAT_MIRROR;
	bool is_mirrored_repeat = repeat_mode == TEXTURE_REPEAT_MIRROR;
	if (is_repeat) {
		int mirror_x = 0;
		int mirror_y = 0;
		if (is_mirrored_repeat) {
			mirror_x = (int)(q.x / texture->get_size().width);
			mirror_y = (int)(q.y / texture->get_size().height);
		}
		q.x = Math::fmod(q.x, texture->get_size().width);
		q.y = Math::fmod(q.y, texture->get_size().height);
		if (mirror_x % 2 == 1) {
			q.x = texture->get_size().width - q.x - 1;
		}
		if (mirror_y % 2 == 1) {
			q.y = texture->get_size().height - q.y - 1;
		}
	} else {
		q = q.min(texture->get_size() - Vector2(1, 1));
	}

	return texture->is_pixel_opaque((int)q.x, (int)q.y);
}

bool Sprite2D::is_editor_region_rect_draggable() const {
	return hframes <= 1 && vframes <= 1 && region_enabled;
}

#ifdef TOOLS_ENABLED
void Sprite2D::_editor_set_dragging_to_resize_rect(bool in_dragging_to_resize_rect) {
	dragging_to_resize_rect = in_dragging_to_resize_rect;
}
bool Sprite2D::_editor_is_dragging_to_resiz_rect() const {
	return dragging_to_resize_rect;
}
#endif

Rect2 Sprite2D::get_rect() const {
	if (texture.is_null()) {
		return Rect2(0, 0, 1, 1);
	}

	Size2i s;

	if (region_enabled) {
		s = region_rect.size;
	} else {
		s = texture->get_size();
	}

	s = s / Point2(hframes, vframes);

	Point2 ofs = _get_rect_offset(s);

	if (s == Size2(0, 0)) {
		s = Size2(1, 1);
	}

	return Rect2(ofs, s);
}

void Sprite2D::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (in_property.name == "frame") {
		in_property.hint = PROPERTY_HINT_RANGE;
		in_property.hint_string = "0," + itos(vframes * hframes - 1) + ",1";
		in_property.usage |= PROPERTY_USAGE_KEYING_INCREMENTS;
	} else if (in_property.name == "frame_coords") {
		in_property.usage |= PROPERTY_USAGE_KEYING_INCREMENTS;
	}
}

void Sprite2D::_texture_changed() {
	// Changes to the texture need to trigger an update to make
	// the editor redraw the sprite with the updated texture.
	if (texture.is_valid()) {
		queue_redraw();
	}
}

void Sprite2D::_emit_region_rect_enabled() {
	if (Engine::get_singleton()->is_editor_hint()) {
		emit_signal("_editor_region_rect_enabled");
	}
}

void Sprite2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_texture", "texture"), &Sprite2D::set_texture);
	ClassRegistry::bind_method(D_METHOD("get_texture"), &Sprite2D::get_texture);

	ClassRegistry::bind_method(D_METHOD("set_centered", "centered"), &Sprite2D::set_centered);
	ClassRegistry::bind_method(D_METHOD("is_centered"), &Sprite2D::is_centered);

	ClassRegistry::bind_method(D_METHOD("set_offset", "offset"), &Sprite2D::set_offset);
	ClassRegistry::bind_method(D_METHOD("get_offset"), &Sprite2D::get_offset);

	ClassRegistry::bind_method(D_METHOD("set_flip_h", "flip_h"), &Sprite2D::set_flip_h);
	ClassRegistry::bind_method(D_METHOD("is_flipped_h"), &Sprite2D::is_flipped_h);

	ClassRegistry::bind_method(D_METHOD("set_flip_v", "flip_v"), &Sprite2D::set_flip_v);
	ClassRegistry::bind_method(D_METHOD("is_flipped_v"), &Sprite2D::is_flipped_v);

	ClassRegistry::bind_method(D_METHOD("set_region_enabled", "enabled"), &Sprite2D::set_region_enabled);
	ClassRegistry::bind_method(D_METHOD("is_region_enabled"), &Sprite2D::is_region_enabled);

	ClassRegistry::bind_method(D_METHOD("is_pixel_opaque", "pos"), &Sprite2D::is_pixel_opaque);

	ClassRegistry::bind_method(D_METHOD("set_region_rect", "rect"), &Sprite2D::set_region_rect);
	ClassRegistry::bind_method(D_METHOD("get_region_rect"), &Sprite2D::get_region_rect);

	ClassRegistry::bind_method(D_METHOD("set_region_filter_clip_enabled", "enabled"), &Sprite2D::set_region_filter_clip_enabled);
	ClassRegistry::bind_method(D_METHOD("is_region_filter_clip_enabled"), &Sprite2D::is_region_filter_clip_enabled);

	ClassRegistry::bind_method(D_METHOD("set_frame", "frame"), &Sprite2D::set_frame);
	ClassRegistry::bind_method(D_METHOD("get_frame"), &Sprite2D::get_frame);

	ClassRegistry::bind_method(D_METHOD("set_frame_coords", "coords"), &Sprite2D::set_frame_coords);
	ClassRegistry::bind_method(D_METHOD("get_frame_coords"), &Sprite2D::get_frame_coords);

	ClassRegistry::bind_method(D_METHOD("set_vframes", "vframes"), &Sprite2D::set_vframes);
	ClassRegistry::bind_method(D_METHOD("get_vframes"), &Sprite2D::get_vframes);

	ClassRegistry::bind_method(D_METHOD("set_hframes", "hframes"), &Sprite2D::set_hframes);
	ClassRegistry::bind_method(D_METHOD("get_hframes"), &Sprite2D::get_hframes);

	ClassRegistry::bind_method(D_METHOD("get_rect"), &Sprite2D::get_rect);

	ADD_SIGNAL(MethodInfo("frame_changed"));
	ADD_SIGNAL(MethodInfo("texture_changed"));

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture");
	ADD_GROUP("Offset", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "centered"), "set_centered", "is_centered");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "offset", PROPERTY_HINT_NONE, "suffix:px"), "set_offset", "get_offset");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "flip_h"), "set_flip_h", "is_flipped_h");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "flip_v"), "set_flip_v", "is_flipped_v");
	ADD_GROUP("Animation", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "hframes", PROPERTY_HINT_RANGE, "1,16384,1"), "set_hframes", "get_hframes");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "vframes", PROPERTY_HINT_RANGE, "1,16384,1"), "set_vframes", "get_vframes");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "frame"), "set_frame", "get_frame");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "frame_coords", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR), "set_frame_coords", "get_frame_coords");

	ADD_GROUP("Region", "region_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "region_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_region_enabled", "is_region_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::RECT2, "region_rect"), "set_region_rect", "get_region_rect");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "region_filter_clip_enabled"), "set_region_filter_clip_enabled", "is_region_filter_clip_enabled");
}

Sprite2D::Sprite2D() {
	if (Engine::get_singleton()->is_editor_hint()) {
		add_user_signal(MethodInfo("_editor_region_rect_enabled"));
	}
}
