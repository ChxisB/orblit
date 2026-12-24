/**************************************************************************/
/*  canvas_item_bindings.cpp                                              */

// What scripts and the editor see of CanvasItem. The order of the calls here is the
// order methods, properties and constants are listed in.

#include "core/object/bind_lists.h"
#include "core/object/class_registry.h"
#include "scene/resources/font.h"
#include "scene/resources/material.h"
#include "scene/resources/mesh.h"
#include "scene/resources/multimesh.h"
#include "scene/resources/style_box.h"
#include "scene/resources/world_planar.h"
#include "scene/stage/canvas_item.h"
#include "scene/stage/canvas_layer.h"

void CanvasItem::register_members() {
	// The header repeats the constant so that it can forward declare Font.
	static_assert(CanvasItem::DEFAULT_FONT_SIZE == Font::DEFAULT_FONT_SIZE);

	ClassRegistry::bind_method(D_METHOD("_top_level_raise_self"), &CanvasItem::_top_level_raise_self);
	_bind_edit_methods();
	_bind_node_methods();
	_bind_draw_methods();
	_bind_query_methods();
	ORBLIT_VIRTUAL_BIND(_draw);
	_bind_properties();
	for (const char *signal_name : { "draw", "visibility_changed", "hidden", "item_rect_changed" }) {
		ADD_SIGNAL(MethodInfo(signal_name));
	}
	_bind_constants();
}

// The editor's undo and drag code reaches these by name.
void CanvasItem::_bind_edit_methods() {
#ifdef TOOLS_ENABLED
	ClassRegistry::bind_method(D_METHOD("_edit_set_state", "state"), &CanvasItem::_edit_set_state);
	ClassRegistry::bind_method(D_METHOD("_edit_get_state"), &CanvasItem::_edit_get_state);
	ClassRegistry::bind_method(D_METHOD("_edit_set_position", "position"), &CanvasItem::_edit_set_position);
	ClassRegistry::bind_method(D_METHOD("_edit_get_position"), &CanvasItem::_edit_get_position);
	ClassRegistry::bind_method(D_METHOD("_edit_set_scale", "scale"), &CanvasItem::_edit_set_scale);
	ClassRegistry::bind_method(D_METHOD("_edit_get_scale"), &CanvasItem::_edit_get_scale);
	ClassRegistry::bind_method(D_METHOD("_edit_set_rect", "rect"), &CanvasItem::_edit_set_rect);
	ClassRegistry::bind_method(D_METHOD("_edit_get_rect"), &CanvasItem::_edit_get_rect);
	ClassRegistry::bind_method(D_METHOD("_edit_use_rect"), &CanvasItem::_edit_use_rect);
	ClassRegistry::bind_method(D_METHOD("_edit_set_rotation", "degrees"), &CanvasItem::_edit_set_rotation);
	ClassRegistry::bind_method(D_METHOD("_edit_get_rotation"), &CanvasItem::_edit_get_rotation);
	ClassRegistry::bind_method(D_METHOD("_edit_use_rotation"), &CanvasItem::_edit_use_rotation);
	ClassRegistry::bind_method(D_METHOD("_edit_set_pivot", "pivot"), &CanvasItem::_edit_set_pivot);
	ClassRegistry::bind_method(D_METHOD("_edit_get_pivot"), &CanvasItem::_edit_get_pivot);
	ClassRegistry::bind_method(D_METHOD("_edit_use_pivot"), &CanvasItem::_edit_use_pivot);
	ClassRegistry::bind_method(D_METHOD("_edit_get_transform"), &CanvasItem::_edit_get_transform);
#endif // TOOLS_ENABLED
}

// Identity, visibility, draw order and the per item colors.
void CanvasItem::_bind_node_methods() {
	ClassRegistry::bind_method(D_METHOD("get_canvas_item"), &CanvasItem::get_canvas_item);

	ClassRegistry::bind_method(D_METHOD("set_visible", "visible"), &CanvasItem::set_visible);
	ClassRegistry::bind_method(D_METHOD("is_visible"), &CanvasItem::is_visible);
	ClassRegistry::bind_method(D_METHOD("is_visible_in_stage"), &CanvasItem::is_visible_in_stage);
	ClassRegistry::bind_method(D_METHOD("show"), &CanvasItem::show);
	ClassRegistry::bind_method(D_METHOD("hide"), &CanvasItem::hide);

	ClassRegistry::bind_method(D_METHOD("queue_redraw"), &CanvasItem::queue_redraw);
	ClassRegistry::bind_method(D_METHOD("move_to_front"), &CanvasItem::move_to_front);
	ClassRegistry::bind_method(D_METHOD("set_as_top_level", "enable"), &CanvasItem::set_as_top_level);
	ClassRegistry::bind_method(D_METHOD("is_set_as_top_level"), &CanvasItem::is_set_as_top_level);

	ClassRegistry::bind_method(D_METHOD("set_light_mask", "light_mask"), &CanvasItem::set_light_mask);
	ClassRegistry::bind_method(D_METHOD("get_light_mask"), &CanvasItem::get_light_mask);
	ClassRegistry::bind_method(D_METHOD("set_modulate", "modulate"), &CanvasItem::set_modulate);
	ClassRegistry::bind_method(D_METHOD("get_modulate"), &CanvasItem::get_modulate);
	ClassRegistry::bind_method(D_METHOD("set_self_modulate", "self_modulate"), &CanvasItem::set_self_modulate);
	ClassRegistry::bind_method(D_METHOD("get_self_modulate"), &CanvasItem::get_self_modulate);

	ClassRegistry::bind_method(D_METHOD("set_z_index", "z_index"), &CanvasItem::set_z_index);
	ClassRegistry::bind_method(D_METHOD("get_z_index"), &CanvasItem::get_z_index);
	ClassRegistry::bind_method(D_METHOD("set_z_as_relative", "enable"), &CanvasItem::set_z_as_relative);
	ClassRegistry::bind_method(D_METHOD("is_z_relative"), &CanvasItem::is_z_relative);
	ClassRegistry::bind_method(D_METHOD("set_y_sort_enabled", "enabled"), &CanvasItem::set_y_sort_enabled);
	ClassRegistry::bind_method(D_METHOD("is_y_sort_enabled"), &CanvasItem::is_y_sort_enabled);
	ClassRegistry::bind_method(D_METHOD("set_draw_behind_parent", "enable"), &CanvasItem::set_draw_behind_parent);
	ClassRegistry::bind_method(D_METHOD("is_draw_behind_parent_enabled"), &CanvasItem::is_draw_behind_parent_enabled);
}

void CanvasItem::_bind_draw_methods() {
	ClassRegistry::bind_method(D_METHOD("draw_line", "from", "to", "color", "width", "antialiased"), &CanvasItem::draw_line, DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_dashed_line", "from", "to", "color", "width", "dash", "aligned", "antialiased"), &CanvasItem::draw_dashed_line, DEFVAL(-1.0), DEFVAL(2.0), DEFVAL(true), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_polyline", "points", "color", "width", "antialiased"), &CanvasItem::draw_polyline, DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_polyline_colors", "points", "colors", "width", "antialiased"), &CanvasItem::draw_polyline_colors, DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_ellipse_arc", "center", "major", "minor", "start_angle", "end_angle", "point_count", "color", "width", "antialiased"), &CanvasItem::draw_ellipse_arc, DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_arc", "center", "radius", "start_angle", "end_angle", "point_count", "color", "width", "antialiased"), &CanvasItem::draw_arc, DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_multiline", "points", "color", "width", "antialiased"), &CanvasItem::draw_multiline, DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_multiline_colors", "points", "colors", "width", "antialiased"), &CanvasItem::draw_multiline_colors, DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_rect", "rect", "color", "filled", "width", "antialiased"), &CanvasItem::draw_rect, DEFVAL(true), DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_circle", "position", "radius", "color", "filled", "width", "antialiased"), &CanvasItem::draw_circle, DEFVAL(true), DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_ellipse", "position", "major", "minor", "color", "filled", "width", "antialiased"), &CanvasItem::draw_ellipse, DEFVAL(true), DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_texture", "texture", "position", "modulate"), &CanvasItem::draw_texture, DEFVAL(Color(1, 1, 1, 1)));
	ClassRegistry::bind_method(D_METHOD("draw_texture_rect", "texture", "rect", "tile", "modulate", "transpose"), &CanvasItem::draw_texture_rect, DEFVAL(Color(1, 1, 1, 1)), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_texture_rect_region", "texture", "rect", "src_rect", "modulate", "transpose", "clip_uv"), &CanvasItem::draw_texture_rect_region, DEFVAL(Color(1, 1, 1, 1)), DEFVAL(false), DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("draw_msdf_texture_rect_region", "texture", "rect", "src_rect", "modulate", "outline", "pixel_range", "scale"), &CanvasItem::draw_msdf_texture_rect_region, DEFVAL(Color(1, 1, 1, 1)), DEFVAL(0.0), DEFVAL(4.0), DEFVAL(1.0));
	ClassRegistry::bind_method(D_METHOD("draw_lcd_texture_rect_region", "texture", "rect", "src_rect", "modulate"), &CanvasItem::draw_lcd_texture_rect_region, DEFVAL(Color(1, 1, 1, 1)));
	ClassRegistry::bind_method(D_METHOD("draw_style_box", "style_box", "rect"), &CanvasItem::draw_style_box);
	ClassRegistry::bind_method(D_METHOD("draw_primitive", "points", "colors", "uvs", "texture"), &CanvasItem::draw_primitive, DEFVAL(Ref<Texture2D>()));
	ClassRegistry::bind_method(D_METHOD("draw_polygon", "points", "colors", "uvs", "texture"), &CanvasItem::draw_polygon, DEFVAL(PackedVector2Array()), DEFVAL(Ref<Texture2D>()));
	ClassRegistry::bind_method(D_METHOD("draw_colored_polygon", "points", "color", "uvs", "texture"), &CanvasItem::draw_colored_polygon, DEFVAL(PackedVector2Array()), DEFVAL(Ref<Texture2D>()));
	ClassRegistry::bind_method(D_METHOD("draw_string", "font", "pos", "text", "alignment", "width", "font_size", "modulate", "justification_flags", "direction", "orientation", "oversampling"), &CanvasItem::draw_string, DEFVAL(HORIZONTAL_ALIGNMENT_LEFT), DEFVAL(-1), DEFVAL(DEFAULT_FONT_SIZE), DEFVAL(Color(1.0, 1.0, 1.0)), DEFVAL(TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND), DEFVAL(TextSystem::DIRECTION_AUTO), DEFVAL(TextSystem::ORIENTATION_HORIZONTAL), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_multiline_string", "font", "pos", "text", "alignment", "width", "font_size", "max_lines", "modulate", "brk_flags", "justification_flags", "direction", "orientation", "oversampling"), &CanvasItem::draw_multiline_string, DEFVAL(HORIZONTAL_ALIGNMENT_LEFT), DEFVAL(-1), DEFVAL(DEFAULT_FONT_SIZE), DEFVAL(-1), DEFVAL(Color(1.0, 1.0, 1.0)), DEFVAL(TextSystem::BREAK_MANDATORY | TextSystem::BREAK_WORD_BOUND), DEFVAL(TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND), DEFVAL(TextSystem::DIRECTION_AUTO), DEFVAL(TextSystem::ORIENTATION_HORIZONTAL), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_string_outline", "font", "pos", "text", "alignment", "width", "font_size", "size", "modulate", "justification_flags", "direction", "orientation", "oversampling"), &CanvasItem::draw_string_outline, DEFVAL(HORIZONTAL_ALIGNMENT_LEFT), DEFVAL(-1), DEFVAL(DEFAULT_FONT_SIZE), DEFVAL(1), DEFVAL(Color(1.0, 1.0, 1.0)), DEFVAL(TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND), DEFVAL(TextSystem::DIRECTION_AUTO), DEFVAL(TextSystem::ORIENTATION_HORIZONTAL), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_multiline_string_outline", "font", "pos", "text", "alignment", "width", "font_size", "max_lines", "size", "modulate", "brk_flags", "justification_flags", "direction", "orientation", "oversampling"), &CanvasItem::draw_multiline_string_outline, DEFVAL(HORIZONTAL_ALIGNMENT_LEFT), DEFVAL(-1), DEFVAL(DEFAULT_FONT_SIZE), DEFVAL(-1), DEFVAL(1), DEFVAL(Color(1.0, 1.0, 1.0)), DEFVAL(TextSystem::BREAK_MANDATORY | TextSystem::BREAK_WORD_BOUND), DEFVAL(TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND), DEFVAL(TextSystem::DIRECTION_AUTO), DEFVAL(TextSystem::ORIENTATION_HORIZONTAL), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_char", "font", "pos", "char", "font_size", "modulate", "oversampling"), &CanvasItem::draw_char, DEFVAL(DEFAULT_FONT_SIZE), DEFVAL(Color(1.0, 1.0, 1.0)), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_char_outline", "font", "pos", "char", "font_size", "size", "modulate", "oversampling"), &CanvasItem::draw_char_outline, DEFVAL(DEFAULT_FONT_SIZE), DEFVAL(-1), DEFVAL(Color(1.0, 1.0, 1.0)), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_mesh", "mesh", "texture", "transform", "modulate"), &CanvasItem::draw_mesh, DEFVAL(Transform2D()), DEFVAL(Color(1, 1, 1, 1)));
	ClassRegistry::bind_method(D_METHOD("draw_multimesh", "multimesh", "texture"), &CanvasItem::draw_multimesh);
	ClassRegistry::bind_method(D_METHOD("draw_set_transform", "position", "rotation", "scale"), &CanvasItem::draw_set_transform, DEFVAL(0.0), DEFVAL(Size2(1.0, 1.0)));
	ClassRegistry::bind_method(D_METHOD("draw_set_transform_matrix", "xform"), &CanvasItem::draw_set_transform_matrix);
	ClassRegistry::bind_method(D_METHOD("draw_animation_slice", "animation_length", "slice_begin", "slice_end", "offset"), &CanvasItem::draw_animation_slice, DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_end_animation"), &CanvasItem::draw_end_animation);
}

// Transforms, render targets and the settings that have get and set methods.
void CanvasItem::_bind_query_methods() {
	ClassRegistry::bind_method(D_METHOD("get_transform"), &CanvasItem::get_transform);
	ClassRegistry::bind_method(D_METHOD("get_global_transform"), &CanvasItem::get_global_transform);
	ClassRegistry::bind_method(D_METHOD("get_global_transform_with_canvas"), &CanvasItem::get_global_transform_with_canvas);
	ClassRegistry::bind_method(D_METHOD("get_viewport_transform"), &CanvasItem::get_viewport_transform);
	ClassRegistry::bind_method(D_METHOD("get_viewport_rect"), &CanvasItem::get_viewport_rect);
	ClassRegistry::bind_method(D_METHOD("get_canvas_transform"), &CanvasItem::get_canvas_transform);
	ClassRegistry::bind_method(D_METHOD("get_screen_transform"), &CanvasItem::get_screen_transform);
	ClassRegistry::bind_method(D_METHOD("get_local_mouse_position"), &CanvasItem::get_local_mouse_position);
	ClassRegistry::bind_method(D_METHOD("get_global_mouse_position"), &CanvasItem::get_global_mouse_position);
	ClassRegistry::bind_method(D_METHOD("get_canvas"), &CanvasItem::get_canvas);
	ClassRegistry::bind_method(D_METHOD("get_canvas_layer_entity"), &CanvasItem::get_canvas_layer_entity);
	ClassRegistry::bind_method(D_METHOD("get_world_2d"), &CanvasItem::get_world_2d);

	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &CanvasItem::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &CanvasItem::get_material);
	ClassRegistry::bind_method(D_METHOD("set_instance_shader_parameter", "name", "value"), &CanvasItem::set_instance_shader_parameter);
	ClassRegistry::bind_method(D_METHOD("get_instance_shader_parameter", "name"), &CanvasItem::get_instance_shader_parameter);
	ClassRegistry::bind_method(D_METHOD("set_use_parent_material", "enable"), &CanvasItem::set_use_parent_material);
	ClassRegistry::bind_method(D_METHOD("get_use_parent_material"), &CanvasItem::get_use_parent_material);

	ClassRegistry::bind_method(D_METHOD("set_notify_local_transform", "enable"), &CanvasItem::set_notify_local_transform);
	ClassRegistry::bind_method(D_METHOD("is_local_transform_notification_enabled"), &CanvasItem::is_local_transform_notification_enabled);
	ClassRegistry::bind_method(D_METHOD("set_notify_transform", "enable"), &CanvasItem::set_notify_transform);
	ClassRegistry::bind_method(D_METHOD("is_transform_notification_enabled"), &CanvasItem::is_transform_notification_enabled);
	ClassRegistry::bind_method(D_METHOD("force_update_transform"), &CanvasItem::force_update_transform);
	ClassRegistry::bind_method(D_METHOD("make_canvas_position_local", "viewport_point"), &CanvasItem::make_canvas_position_local);
	ClassRegistry::bind_method(D_METHOD("make_input_local", "event"), &CanvasItem::make_input_local);

	ClassRegistry::bind_method(D_METHOD("set_visibility_layer", "layer"), &CanvasItem::set_visibility_layer);
	ClassRegistry::bind_method(D_METHOD("get_visibility_layer"), &CanvasItem::get_visibility_layer);
	ClassRegistry::bind_method(D_METHOD("set_visibility_layer_bit", "layer", "enabled"), &CanvasItem::set_visibility_layer_bit);
	ClassRegistry::bind_method(D_METHOD("get_visibility_layer_bit", "layer"), &CanvasItem::get_visibility_layer_bit);
	ClassRegistry::bind_method(D_METHOD("set_texture_filter", "mode"), &CanvasItem::set_texture_filter);
	ClassRegistry::bind_method(D_METHOD("get_texture_filter"), &CanvasItem::get_texture_filter);
	ClassRegistry::bind_method(D_METHOD("set_texture_repeat", "mode"), &CanvasItem::set_texture_repeat);
	ClassRegistry::bind_method(D_METHOD("get_texture_repeat"), &CanvasItem::get_texture_repeat);
	ClassRegistry::bind_method(D_METHOD("set_clip_children_mode", "mode"), &CanvasItem::set_clip_children_mode);
	ClassRegistry::bind_method(D_METHOD("get_clip_children_mode"), &CanvasItem::get_clip_children_mode);
	ClassRegistry::bind_method(D_METHOD("set_oversampling_with_scale", "enabled"), &CanvasItem::set_oversampling_with_scale);
	ClassRegistry::bind_method(D_METHOD("get_oversampling_with_scale"), &CanvasItem::get_oversampling_with_scale);
}

void CanvasItem::_bind_properties() {
	const StringName class_name = get_static_class_name();
	add_bound_group(class_name, "Visibility", "", {
														  { { Variant::BOOL, "visible" }, "set_visible", "is_visible" },
														  { { Variant::COLOR, "modulate" }, "set_modulate", "get_modulate" },
														  { { Variant::COLOR, "self_modulate" }, "set_self_modulate", "get_self_modulate" },
														  { { Variant::BOOL, "show_behind_parent" }, "set_draw_behind_parent", "is_draw_behind_parent_enabled" },
														  { { Variant::BOOL, "top_level" }, "set_as_top_level", "is_set_as_top_level" },
														  { { Variant::INT, "clip_children", PROPERTY_HINT_ENUM, "Disabled,Clip Only,Clip + Draw" }, "set_clip_children_mode", "get_clip_children_mode" },
														  { { Variant::INT, "oversampling_with_scale", PROPERTY_HINT_ENUM, "Inherit,Disabled,Enabled" }, "set_oversampling_with_scale", "get_oversampling_with_scale" },
														  { { Variant::INT, "light_mask", PROPERTY_HINT_LAYERS_2D_RENDER }, "set_light_mask", "get_light_mask" },
														  { { Variant::INT, "visibility_layer", PROPERTY_HINT_LAYERS_2D_RENDER }, "set_visibility_layer", "get_visibility_layer" },
												  });

	const String z_range = itos(RenderingSystemEnums::CANVAS_ITEM_Z_MIN) + "," + itos(RenderingSystemEnums::CANVAS_ITEM_Z_MAX) + ",1";
	add_bound_group(class_name, "Ordering", "", {
														{ { Variant::INT, "z_index", PROPERTY_HINT_RANGE, z_range }, "set_z_index", "get_z_index" },
														{ { Variant::BOOL, "z_as_relative" }, "set_z_as_relative", "is_z_relative" },
														{ { Variant::BOOL, "y_sort_enabled" }, "set_y_sort_enabled", "is_y_sort_enabled" },
												});

	add_bound_group(class_name, "Texture", "texture_", {
															   { { Variant::INT, "texture_filter", PROPERTY_HINT_ENUM, "Inherit,Nearest,Linear,Nearest Mipmap,Linear Mipmap,Nearest Mipmap Anisotropic,Linear Mipmap Anisotropic" }, "set_texture_filter", "get_texture_filter" },
															   { { Variant::INT, "texture_repeat", PROPERTY_HINT_ENUM, "Inherit,Disabled,Enabled,Mirror" }, "set_texture_repeat", "get_texture_repeat" },
													   });

	add_bound_group(class_name, "Material", "", {
														{ { Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "CanvasItemMaterial,ShaderMaterial" }, "set_material", "get_material" },
														{ { Variant::BOOL, "use_parent_material" }, "set_use_parent_material", "get_use_parent_material" },
												});

	// Entity declares this property. Its default is repeated so that the class reference lists it here.
	ADD_PROPERTY_DEFAULT("physics_interpolation_mode", PhysicsInterpolationMode::PHYSICS_INTERPOLATION_MODE_INHERIT);
}

void CanvasItem::_bind_constants() {
	BIND_CONSTANT_LIST(NOTIFICATION_TRANSFORM_CHANGED, NOTIFICATION_LOCAL_TRANSFORM_CHANGED, NOTIFICATION_DRAW,
			NOTIFICATION_VISIBILITY_CHANGED, NOTIFICATION_ENTER_CANVAS, NOTIFICATION_EXIT_CANVAS, NOTIFICATION_WORLD_2D_CHANGED);
	BIND_ENUM_LIST(TextureFilter, TEXTURE_FILTER_PARENT_NODE, TEXTURE_FILTER_NEAREST, TEXTURE_FILTER_LINEAR,
			TEXTURE_FILTER_NEAREST_WITH_MIPMAPS, TEXTURE_FILTER_LINEAR_WITH_MIPMAPS,
			TEXTURE_FILTER_NEAREST_WITH_MIPMAPS_ANISOTROPIC, TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC,
			TEXTURE_FILTER_MAX);
	BIND_ENUM_LIST(TextureRepeat, TEXTURE_REPEAT_PARENT_NODE, TEXTURE_REPEAT_DISABLED, TEXTURE_REPEAT_ENABLED,
			TEXTURE_REPEAT_MIRROR, TEXTURE_REPEAT_MAX);
	BIND_ENUM_LIST(ClipChildrenMode, CLIP_CHILDREN_DISABLED, CLIP_CHILDREN_ONLY, CLIP_CHILDREN_AND_DRAW,
			CLIP_CHILDREN_MAX);
	BIND_ENUM_LIST(OversamplingWithScale, OVERSAMPLING_WITH_SCALE_PARENT_NODE, OVERSAMPLING_WITH_SCALE_DISABLED,
			OVERSAMPLING_WITH_SCALE_ENABLED, OVERSAMPLING_WITH_SCALE_MAX);
}
