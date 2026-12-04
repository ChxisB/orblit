/**************************************************************************/
/*  canvas_item.h                                                         */

#pragma once

#include "scene/resources/texture.h"
#include "scene/stage/entity.h"
#include "systems/rendering/rendering_system_enums.h"
#include "systems/text/text_system.h"

class CanvasLayer;
class Font;
class Material;
class Mesh;
class MultiMesh;
class StyleBox;
class Window;
class World2D;

class CanvasItem : public Entity {
	ORBLIT_CLASS(CanvasItem, Entity);

	friend class CanvasLayer;

public:
	static constexpr AncestralClass static_ancestral_class = AncestralClass::CANVAS_ITEM;

	enum TextureFilter {
		TEXTURE_FILTER_PARENT_NODE,
		TEXTURE_FILTER_NEAREST,
		TEXTURE_FILTER_LINEAR,
		TEXTURE_FILTER_NEAREST_WITH_MIPMAPS,
		TEXTURE_FILTER_LINEAR_WITH_MIPMAPS,
		TEXTURE_FILTER_NEAREST_WITH_MIPMAPS_ANISOTROPIC,
		TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC,
		TEXTURE_FILTER_MAX
	};

	enum TextureRepeat {
		TEXTURE_REPEAT_PARENT_NODE,
		TEXTURE_REPEAT_DISABLED,
		TEXTURE_REPEAT_ENABLED,
		TEXTURE_REPEAT_MIRROR,
		TEXTURE_REPEAT_MAX,
	};

	enum ClipChildrenMode {
		CLIP_CHILDREN_DISABLED,
		CLIP_CHILDREN_ONLY,
		CLIP_CHILDREN_AND_DRAW,
		CLIP_CHILDREN_MAX,
	};

	enum OversamplingWithScale {
		OVERSAMPLING_WITH_SCALE_PARENT_NODE,
		OVERSAMPLING_WITH_SCALE_DISABLED,
		OVERSAMPLING_WITH_SCALE_ENABLED,
		OVERSAMPLING_WITH_SCALE_MAX,
	};

private:
	mutable SelfList<Entity> xform_change;

	RID canvas_item;
	StringName canvas_group;

	CanvasLayer *canvas_layer = nullptr;

	Color modulate = Color(1, 1, 1, 1);
	Color self_modulate = Color(1, 1, 1, 1);

	struct Data {
		// An unordered vector of `CanvasItem` children only.
		// This is a subset of the `Entity::children`, purely
		// an optimization for faster traversal.
		LocalVector<CanvasItem *> canvas_item_children;
		uint32_t index_in_parent = UINT32_MAX;
	} data;

	int light_mask = 1;
	uint32_t visibility_layer = 1;

	int z_index = 0;
	bool z_relative = true;
	bool y_sort_enabled = false;

	static constexpr int DEFAULT_FONT_SIZE = 16; // Keep synced with font.h.

	Window *window = nullptr;
	bool visible = true;
	bool parent_visible_in_tree = false;
	bool pending_update = false;
	bool draw_commands_dirty = false;
	bool top_level = false;
	bool drawing = false;
	bool block_transform_notify = false;
	bool behind = false;
	bool use_parent_material = false;
	bool notify_local_transform = false;
	bool notify_transform = false;
	bool hide_clip_children = false;
#ifdef TOOLS_ENABLED
	mutable HashMap<StringName, StringName> instance_parameter_cache;
#endif
	OversamplingWithScale oversampling_with_scale = OVERSAMPLING_WITH_SCALE_PARENT_NODE;
	double oversampling_override = -1.0;
	bool is_oversampling_with_scale_cache = false;
	double oversampling_override_cache = -1.0;

	void _update_oversampling(bool in_propagate = false);
	bool _is_oversampling_with_scale() const;

	ClipChildrenMode clip_children_mode = CLIP_CHILDREN_DISABLED;

	mutable RenderingSystemEnums::CanvasItemTextureFilter texture_filter_cache = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR;
	mutable RenderingSystemEnums::CanvasItemTextureRepeat texture_repeat_cache = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED;
	TextureFilter texture_filter = TEXTURE_FILTER_PARENT_NODE;
	TextureRepeat texture_repeat = TEXTURE_REPEAT_PARENT_NODE;

	Ref<Material> material;
	mutable HashMap<StringName, Variant> instance_shader_parameters;
	mutable HashMap<StringName, StringName> instance_shader_parameter_property_remap;

	mutable Transform2D global_transform;
	mutable MTFlag global_invalid;

	_FORCE_INLINE_ bool _is_global_invalid() const { return is_group_processing() ? global_invalid.mt.is_set() : global_invalid.st; }
	void _set_global_invalid(bool in_invalid) const;

	void _top_level_raise_self();

	void _propagate_visibility_changed(bool in_parent_visible_in_tree);
	void _handle_visibility_change(bool in_visible);

	virtual void _top_level_changed();
	virtual void _top_level_changed_on_parent();

	void _redraw_callback();

	void _enter_canvas();
	void _exit_canvas();

	void _window_visibility_changed();

	void _notify_transform(CanvasItem *in_node_arg);

	static CanvasItem *current_item_drawn;
	friend class Viewport;
	void _refresh_texture_repeat_cache() const;
	void _update_texture_repeat_changed(bool in_propagate);
	void _refresh_texture_filter_cache() const;
	void _update_texture_filter_changed(bool in_propagate);

	void _notify_transform_deferred();
	const StringName *_instance_shader_parameter_get_remap(const StringName &in_name_arg) const;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
#ifdef TOOLS_ENABLED
	bool _property_can_revert(const StringName &in_name_arg) const;
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const;
#endif

	virtual void _physics_interpolated_changed() override;

	virtual void _update_self_texture_repeat(RenderingSystemEnums::CanvasItemTextureRepeat in_texture_repeat);
	virtual void _update_self_texture_filter(RenderingSystemEnums::CanvasItemTextureFilter in_texture_filter);

	_FORCE_INLINE_ void _notify_transform() {
		_notify_transform(this);
		if (is_inside_stage() && !block_transform_notify && notify_local_transform) {
			notification(NOTIFICATION_LOCAL_TRANSFORM_CHANGED);
		}
	}

	void item_rect_changed(bool in_size_changed = true);

	void set_canvas_item_use_identity_transform(bool in_enable);

	void _notification(int in_what);
	static void register_members();

	void _validate_property(PropertyInfo &in_property) const;

	_FORCE_INLINE_ void set_hide_clip_children(bool in_value) { hide_clip_children = in_value; }

	ORBLIT_VIRTUAL0(_draw)

public:
	enum {
		NOTIFICATION_TRANSFORM_CHANGED = 2000, // Keep in sync with Stage.
		NOTIFICATION_DRAW = 30,
		NOTIFICATION_VISIBILITY_CHANGED = 31,
		NOTIFICATION_ENTER_CANVAS = 32,
		NOTIFICATION_EXIT_CANVAS = 33,
		NOTIFICATION_LOCAL_TRANSFORM_CHANGED = 35,
		NOTIFICATION_WORLD_2D_CHANGED = 36,
	};

	/* EDITOR AND DEBUGGING */

#ifdef DEBUG_ENABLED
	// Save and restore a CanvasItem state
	virtual void _edit_set_state(const Dictionary &in_state_arg) {}
	virtual Dictionary _edit_get_state() const { return Dictionary(); }

	// Used to move the node
	virtual void _edit_set_position(const Point2 &in_position) = 0;
	virtual Point2 _edit_get_position() const = 0;

	// Used to scale the node
	virtual void _edit_set_scale(const Size2 &in_scale) = 0;
	virtual Size2 _edit_get_scale() const = 0;

	// Used to rotate the node
	virtual bool _edit_use_rotation() const { return false; }
	virtual void _edit_set_rotation(real_t in_rotation) {}
	virtual real_t _edit_get_rotation() const { return 0.0; }

	// Used to resize/move the node
	virtual void _edit_set_rect(const Rect2 &in_rect_arg) {}
	virtual Size2 _edit_get_minimum_size() const { return Size2(-1, -1); } // LOOKS WEIRD

	// Used to set a pivot
	virtual bool _edit_use_pivot() const { return false; }
	virtual void _edit_set_pivot(const Point2 &in_pivot) {}
	virtual Point2 _edit_get_pivot() const { return Point2(); }

	virtual Transform2D _edit_get_transform() const;

	// Select the node.
	virtual bool _edit_is_selected_on_click(const Point2 &in_point, double in_tolerance) const;

	// Used to resize/move the node.
	virtual bool _edit_use_rect() const { return false; } // Maybe replace with _edit_get_editmode().
	virtual Rect2 _edit_get_rect() const { return Rect2(0, 0, 0, 0); }
#endif // DEBUG_ENABLED

	void update_draw_order();

	/* VISIBILITY */

	void set_visible(bool in_visible);
	bool is_visible() const;
	bool is_visible_in_stage() const;
	void show();
	void hide();

	void queue_redraw();
	void move_to_front();

	void set_clip_children_mode(ClipChildrenMode in_clip_mode);
	ClipChildrenMode get_clip_children_mode() const;

	virtual void set_light_mask(int in_light_mask);
	int get_light_mask() const;

	void set_modulate(const Color &in_modulate);
	Color get_modulate() const;
	Color get_modulate_in_tree() const;

	virtual void set_self_modulate(const Color &in_self_modulate);
	Color get_self_modulate() const;

	void set_visibility_layer(uint32_t in_visibility_layer);
	uint32_t get_visibility_layer() const;

	void set_visibility_layer_bit(uint32_t in_visibility_layer, bool in_enable);
	bool get_visibility_layer_bit(uint32_t in_visibility_layer) const;

	/* ORDERING */

	virtual void set_z_index(int in_z);
	int get_z_index() const;
	int get_effective_z_index() const;

	void set_z_as_relative(bool in_enabled);
	bool is_z_relative() const;

	virtual void set_y_sort_enabled(bool in_enabled);
	virtual bool is_y_sort_enabled() const;

	/* DRAWING API */

	void draw_dashed_line(const Point2 &in_from, const Point2 &in_to, const Color &in_color, real_t in_width_arg = -1.0, real_t in_dash = 2.0, bool in_aligned = true, bool in_antialiased = false);
	void draw_line(const Point2 &in_from, const Point2 &in_to, const Color &in_color, real_t in_width_arg = -1.0, bool in_antialiased = false);
	void draw_polyline(const Vector<Point2> &in_points_arg, const Color &in_color, real_t in_width_arg = -1.0, bool in_antialiased = false);
	void draw_polyline_colors(const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, real_t in_width_arg = -1.0, bool in_antialiased = false);
	void draw_ellipse_arc(const Vector2 &in_center, real_t in_major, real_t in_minor, real_t in_start_angle, real_t in_end_angle, int in_point_count, const Color &in_color, real_t in_width_arg = -1.0, bool in_antialiased = false);
	void draw_arc(const Vector2 &in_center, real_t in_radius, real_t in_start_angle, real_t in_end_angle, int in_point_count, const Color &in_color, real_t in_width_arg = -1.0, bool in_antialiased = false);
	void draw_multiline(const Vector<Point2> &in_points_arg, const Color &in_color, real_t in_width_arg = -1.0, bool in_antialiased = false);
	void draw_multiline_colors(const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, real_t in_width_arg = -1.0, bool in_antialiased = false);
	void draw_rect(const Rect2 &in_rect_arg, const Color &in_color, bool in_filled = true, real_t in_width_arg = -1.0, bool in_antialiased = false);
	void draw_ellipse(const Point2 &in_pos_arg, real_t in_major, real_t in_minor, const Color &in_color, bool in_filled = true, real_t in_width_arg = -1.0, bool in_antialiased = false);
	void draw_circle(const Point2 &in_pos_arg, real_t in_radius, const Color &in_color, bool in_filled = true, real_t in_width_arg = -1.0, bool in_antialiased = false);
	void draw_texture(RequiredParam<Texture2D> in_texture, const Point2 &in_pos_arg, const Color &in_modulate = Color(1, 1, 1, 1));
	void draw_texture_rect(RequiredParam<Texture2D> in_texture, const Rect2 &in_rect_arg, bool in_tile = false, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false);
	void draw_texture_rect_region(RequiredParam<Texture2D> in_texture, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false, bool in_clip_uv = false);
	void draw_msdf_texture_rect_region(RequiredParam<Texture2D> in_texture, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate = Color(1, 1, 1), double in_outline = 0.0, double in_pixel_range = 4.0, double in_scale = 1.0);
	void draw_lcd_texture_rect_region(RequiredParam<Texture2D> in_texture, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate = Color(1, 1, 1));
	void draw_style_box(RequiredParam<StyleBox> in_style_box, const Rect2 &in_rect_arg);
	void draw_primitive(const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, const Vector<Point2> &in_uvs, Ref<Texture2D> in_texture = Ref<Texture2D>());
	void draw_polygon(const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, const Vector<Point2> &in_uvs = Vector<Point2>(), Ref<Texture2D> in_texture = Ref<Texture2D>());
	void draw_colored_polygon(const Vector<Point2> &in_points_arg, const Color &in_color, const Vector<Point2> &in_uvs = Vector<Point2>(), Ref<Texture2D> in_texture = Ref<Texture2D>());

	void draw_mesh(RequiredParam<Mesh> in_mesh, const Ref<Texture2D> &in_texture, const Transform2D &in_transform = Transform2D(), const Color &in_modulate = Color(1, 1, 1));
	void draw_multimesh(RequiredParam<MultiMesh> in_multimesh, const Ref<Texture2D> &in_texture);

	void draw_string(RequiredParam<Font> in_font, const Point2 &in_pos_arg, const String &in_text, HorizontalAlignment in_alignment = HORIZONTAL_ALIGNMENT_LEFT, float in_width_arg = -1, int in_font_size = DEFAULT_FONT_SIZE, const Color &in_modulate = Color(1.0, 1.0, 1.0), BitField<TextSystem::JustificationFlag> in_jst_flags = TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND, TextSystem::Direction in_direction = TextSystem::DIRECTION_AUTO, TextSystem::Orientation in_orientation = TextSystem::ORIENTATION_HORIZONTAL, float in_oversampling = 0.0) const;
	void draw_multiline_string(RequiredParam<Font> in_font, const Point2 &in_pos_arg, const String &in_text, HorizontalAlignment in_alignment = HORIZONTAL_ALIGNMENT_LEFT, float in_width_arg = -1, int in_font_size = DEFAULT_FONT_SIZE, int in_max_lines = -1, const Color &in_modulate = Color(1.0, 1.0, 1.0), BitField<TextSystem::LineBreakFlag> in_brk_flags = TextSystem::BREAK_MANDATORY | TextSystem::BREAK_WORD_BOUND, BitField<TextSystem::JustificationFlag> in_jst_flags = TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND, TextSystem::Direction in_direction = TextSystem::DIRECTION_AUTO, TextSystem::Orientation in_orientation = TextSystem::ORIENTATION_HORIZONTAL, float in_oversampling = 0.0) const;

	void draw_string_outline(RequiredParam<Font> in_font, const Point2 &in_pos_arg, const String &in_text, HorizontalAlignment in_alignment = HORIZONTAL_ALIGNMENT_LEFT, float in_width_arg = -1, int in_font_size = DEFAULT_FONT_SIZE, int in_size_arg = 1, const Color &in_modulate = Color(1.0, 1.0, 1.0), BitField<TextSystem::JustificationFlag> in_jst_flags = TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND, TextSystem::Direction in_direction = TextSystem::DIRECTION_AUTO, TextSystem::Orientation in_orientation = TextSystem::ORIENTATION_HORIZONTAL, float in_oversampling = 0.0) const;
	void draw_multiline_string_outline(RequiredParam<Font> in_font, const Point2 &in_pos_arg, const String &in_text, HorizontalAlignment in_alignment = HORIZONTAL_ALIGNMENT_LEFT, float in_width_arg = -1, int in_font_size = DEFAULT_FONT_SIZE, int in_max_lines = -1, int in_size_arg = 1, const Color &in_modulate = Color(1.0, 1.0, 1.0), BitField<TextSystem::LineBreakFlag> in_brk_flags = TextSystem::BREAK_MANDATORY | TextSystem::BREAK_WORD_BOUND, BitField<TextSystem::JustificationFlag> in_jst_flags = TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND, TextSystem::Direction in_direction = TextSystem::DIRECTION_AUTO, TextSystem::Orientation in_orientation = TextSystem::ORIENTATION_HORIZONTAL, float in_oversampling = 0.0) const;

	void draw_char(RequiredParam<Font> in_font, const Point2 &in_pos_arg, const String &in_char, int in_font_size = DEFAULT_FONT_SIZE, const Color &in_modulate = Color(1.0, 1.0, 1.0), float in_oversampling = 0.0) const;
	void draw_char_outline(RequiredParam<Font> in_font, const Point2 &in_pos_arg, const String &in_char, int in_font_size = DEFAULT_FONT_SIZE, int in_size_arg = 1, const Color &in_modulate = Color(1.0, 1.0, 1.0), float in_oversampling = 0.0) const;

	void draw_set_transform(const Point2 &in_offset_arg, real_t in_rot = 0.0, const Size2 &in_scale = Size2(1.0, 1.0));
	void draw_set_transform_matrix(const Transform2D &in_matrix);
	void draw_animation_slice(double in_animation_length, double in_slice_begin, double in_slice_end, double in_offset_arg = 0);
	void draw_end_animation();

	static CanvasItem *get_current_item_drawn();

	/* RECT / TRANSFORM */

	void set_as_top_level(bool in_top_level);
	bool is_set_as_top_level() const;

	void set_draw_behind_parent(bool in_enable);
	bool is_draw_behind_parent_enabled() const;

	CanvasItem *get_parent_item() const;

	virtual Transform2D get_transform() const = 0;

	virtual Transform2D get_global_transform() const;
	virtual Transform2D get_global_transform_const() const;
	virtual Transform2D get_global_transform_with_canvas() const;
	virtual Transform2D get_screen_transform() const;

	CanvasItem *get_top_level() const;
	_FORCE_INLINE_ RID get_canvas_item() const {
		return canvas_item;
	}

	void set_block_transform_notify(bool in_enable);
	bool is_block_transform_notify_enabled() const;

	Transform2D get_canvas_transform() const;
	Transform2D get_viewport_transform() const;
	Rect2 get_viewport_rect() const;
	RID get_viewport_rid() const;
	RID get_canvas() const;
	ObjectID get_canvas_layer_instance_id() const;
	Ref<World2D> get_world_2d() const;

	virtual void set_material(const Ref<Material> &in_material);
	Ref<Material> get_material() const;

	void set_instance_shader_parameter(const StringName &in_name_arg, const Variant &in_value);
	Variant get_instance_shader_parameter(const StringName &in_name_arg) const;

	virtual void set_use_parent_material(bool in_use_parent_material);
	bool get_use_parent_material() const;

	RequiredResult<InputEvent> make_input_local(RequiredParam<InputEvent> in_event) const;
	Vector2 make_canvas_position_local(const Vector2 &screen_point) const;

	Vector2 get_global_mouse_position() const;
	Vector2 get_local_mouse_position() const;

	void set_notify_local_transform(bool in_enable);
	bool is_local_transform_notification_enabled() const;

	void set_notify_transform(bool in_enable);
	bool is_transform_notification_enabled() const;

	void force_update_transform();

	virtual void set_texture_filter(TextureFilter in_texture_filter);
	TextureFilter get_texture_filter() const;

	virtual void set_texture_repeat(TextureRepeat in_texture_repeat);
	TextureRepeat get_texture_repeat() const;

	TextureFilter get_texture_filter_in_tree() const;
	TextureRepeat get_texture_repeat_in_tree() const;

	OversamplingWithScale get_oversampling_with_scale() const;
	void set_oversampling_with_scale(OversamplingWithScale in_mode);

	// Used by control nodes to retrieve the parent's anchorable area
	virtual Rect2 get_anchorable_rect() const { return Rect2(0, 0, 0, 0); }

	int get_canvas_layer() const;
	CanvasLayer *get_canvas_layer_entity() const;

	virtual PackedStringArray get_configuration_warnings() const override;

	CanvasItem();
	~CanvasItem();
};

DECLARE_VARIANT_ENUM(CanvasItem::TextureFilter)
DECLARE_VARIANT_ENUM(CanvasItem::TextureRepeat)
DECLARE_VARIANT_ENUM(CanvasItem::ClipChildrenMode)
DECLARE_VARIANT_ENUM(CanvasItem::OversamplingWithScale)

class CanvasTexture : public Texture2D {
	ORBLIT_CLASS(CanvasTexture, Texture2D);
	OBJ_SAVE_TYPE(Texture2D); // Saves derived classes with common type so they can be interchanged.

	Ref<Texture2D> diffuse_texture;
	Ref<Texture2D> normal_texture;
	Ref<Texture2D> specular_texture;
	Color specular = Color(1, 1, 1, 1);
	real_t shininess = 1.0;

	RID canvas_texture;

	CanvasItem::TextureFilter texture_filter = CanvasItem::TEXTURE_FILTER_PARENT_NODE;
	CanvasItem::TextureRepeat texture_repeat = CanvasItem::TEXTURE_REPEAT_PARENT_NODE;

protected:
	static void register_members();

public:
	void set_diffuse_texture(const Ref<Texture2D> &in_diffuse);
	Ref<Texture2D> get_diffuse_texture() const;

	void set_normal_texture(const Ref<Texture2D> &in_normal);
	Ref<Texture2D> get_normal_texture() const;

	void set_specular_texture(const Ref<Texture2D> &in_specular);
	Ref<Texture2D> get_specular_texture() const;

	void set_specular_color(const Color &in_color);
	Color get_specular_color() const;

	void set_specular_shininess(real_t in_shininess);
	real_t get_specular_shininess() const;

	void set_texture_filter(CanvasItem::TextureFilter in_filter);
	CanvasItem::TextureFilter get_texture_filter() const;

	void set_texture_repeat(CanvasItem::TextureRepeat in_repeat);
	CanvasItem::TextureRepeat get_texture_repeat() const;

	virtual int get_width() const override;
	virtual int get_height() const override;

	virtual bool is_pixel_opaque(int in_x_arg, int in_y_arg) const override;
	virtual bool has_alpha() const override;

	virtual Ref<Image> get_image() const override;

	virtual RID get_rid() const override;

	CanvasTexture();
	~CanvasTexture();
};
