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

// A node drawn on a 2D canvas. Control and the planar entities share this base.
class CanvasItem : public Entity {
	ORBLIT_CLASS(CanvasItem, Entity);

	friend class CanvasLayer; // Pushes layer visibility into the items below it.
	friend class Viewport; // Pushes its default filter and repeat into the items below it.

public:
	static constexpr AncestralClass static_ancestral_class = AncestralClass::CANVAS_ITEM;

	// PARENT_NODE takes the setting of the nearest CanvasItem ancestor.
	// The other values are numbered like the server enums they are cast to.
	enum TextureFilter {
		TEXTURE_FILTER_PARENT_NODE,
		TEXTURE_FILTER_NEAREST,
		TEXTURE_FILTER_LINEAR,
		TEXTURE_FILTER_NEAREST_WITH_MIPMAPS,
		TEXTURE_FILTER_LINEAR_WITH_MIPMAPS,
		TEXTURE_FILTER_NEAREST_WITH_MIPMAPS_ANISOTROPIC,
		TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC,
		TEXTURE_FILTER_MAX // Count of modes, not a mode.
	};
	enum TextureRepeat {
		TEXTURE_REPEAT_PARENT_NODE,
		TEXTURE_REPEAT_DISABLED, // Edge texels stretch past the edge.
		TEXTURE_REPEAT_ENABLED,
		TEXTURE_REPEAT_MIRROR, // Every other copy is flipped.
		TEXTURE_REPEAT_MAX,
	};
	// Numbered like RenderingSystemEnums::CanvasGroupMode.
	enum ClipChildrenMode {
		CLIP_CHILDREN_DISABLED,
		CLIP_CHILDREN_ONLY, // This item is only the mask.
		CLIP_CHILDREN_AND_DRAW, // This item is the mask and still shows.
		CLIP_CHILDREN_MAX,
	};
	enum OversamplingWithScale {
		OVERSAMPLING_WITH_SCALE_PARENT_NODE,
		OVERSAMPLING_WITH_SCALE_DISABLED,
		OVERSAMPLING_WITH_SCALE_ENABLED,
		OVERSAMPLING_WITH_SCALE_MAX,
	};

	enum {
		NOTIFICATION_DRAW = 30,
		NOTIFICATION_VISIBILITY_CHANGED = 31,
		NOTIFICATION_ENTER_CANVAS = 32,
		NOTIFICATION_EXIT_CANVAS = 33,
		NOTIFICATION_LOCAL_TRANSFORM_CHANGED = 35,
		NOTIFICATION_WORLD_2D_CHANGED = 36,
		NOTIFICATION_TRANSFORM_CHANGED = 2000, // Keep in sync with Stage.
	};

private:
	static constexpr int DEFAULT_FONT_SIZE = 16; // Keep synced with font.h.

	// The global transform as last computed. The flag is atomic while a processing group runs.
	struct GlobalTransform {
		Transform2D value;
		MTFlag stale;
	};
	struct Redraw {
		bool queued = false; // Stays set while drawing, so _draw() cannot queue itself again.
		bool has_commands = false; // The server still holds the last draw.
	};
	struct Oversampling {
		OversamplingWithScale mode = OVERSAMPLING_WITH_SCALE_PARENT_NODE;
		bool applies = false; // The mode after inheritance, as of the last update.
		double scale = -1.0; // Largest axis of the global scale while it applies.
		double held_level = -1.0; // Level referenced in the text and DPI texture caches.
	};
	struct Ordering {
		int z_index = 0;
		bool z_relative = true;
		bool y_sort = false;
		bool behind_parent = false;
	};
	struct TransformNotify {
		bool local = false;
		bool global = false;
		bool blocked = false;
	};
	struct InstanceParameters {
		HashMap<StringName, Variant> overrides; // Values set on this item, saved with it.
		HashMap<StringName, StringName> by_property; // Property name to shader parameter name.
#ifdef TOOLS_ENABLED
		HashMap<StringName, StringName> listed; // The same, for listed properties only.
#endif
	};

	mutable GlobalTransform global_cache;
	mutable InstanceParameters instance_params;
	mutable SelfList<Entity> xform_change;
	Redraw redraw;
	bool drawing = false; // Inside the draw pass, where draw_* calls are allowed.
	Oversampling oversampling;
	Ordering ordering;
	TransformNotify notify;

	RID canvas_item;
	StringName canvas_group; // Group of the root items of one canvas. Empty below another item.
	CanvasLayer *canvas_layer = nullptr;
	Window *window = nullptr; // Set while this item follows the window's visibility.

	// The CanvasItem children only, in no order. Walking these skips a cast per child.
	LocalVector<CanvasItem *> item_children;
	uint32_t index_in_parent = UINT32_MAX; // Slot in the parent's item_children.

	bool visible = true;
	bool parent_visible_in_tree = false;
	bool top_level = false;
	ClipChildrenMode clip_children_mode = CLIP_CHILDREN_DISABLED;
	bool hide_clip_children = false;

	Color modulate = Color(1, 1, 1, 1);
	Color self_modulate = Color(1, 1, 1, 1);
	Ref<Material> material;
	bool use_parent_material = false;
	int light_mask = 1;
	uint32_t visibility_layer = 1;

	// What this item asks for, and what that resolves to through the ancestors.
	TextureFilter texture_filter = TEXTURE_FILTER_PARENT_NODE;
	TextureRepeat texture_repeat = TEXTURE_REPEAT_PARENT_NODE;
	mutable RenderingSystemEnums::CanvasItemTextureFilter texture_filter_cache = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR;
	mutable RenderingSystemEnums::CanvasItemTextureRepeat texture_repeat_cache = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED;

	static CanvasItem *current_item_drawn;

	// Visibility.
	void _propagate_visibility_changed(bool in_parent_visible_in_tree);
	void _handle_visibility_change(bool in_visible);
	void _window_visibility_changed();

	// Stage and canvas membership.
	void _enter_stage();
	void _exit_stage();
	void _join_parent();
	void _watch_host_visibility(Entity *in_parent);
	void _leave_parent();
	void _enter_canvas();
	void _enter_root_canvas();
	void _exit_canvas();
	void _attach_to(RID in_parent);
	[[nodiscard]] CanvasLayer *_find_canvas_layer();
	void _top_level_raise_self();
	virtual void _top_level_changed();
	virtual void _top_level_changed_on_parent();

	// Drawing.
	void _redraw_callback();
	void _run_draw_pass();
	void _hold_oversampling_level(double in_level);
	void _release_oversampling_level();
	void _update_oversampling(bool in_propagate = false);
	[[nodiscard]] bool _is_oversampling_with_scale() const;

	// Transforms.
	[[nodiscard]] _FORCE_INLINE_ bool _is_global_invalid() const { return is_group_processing() ? global_cache.stale.mt.is_set() : global_cache.stale.st; }
	void _set_global_invalid(bool in_invalid) const;
	void _notify_transform(CanvasItem *in_node_arg);
	void _queue_transform_notification(CanvasItem *in_item);
	void _notify_transform_deferred();

	// Sampling.
	void _refresh_texture_filter_cache() const;
	void _refresh_texture_repeat_cache() const;
	void _update_texture_filter_changed(bool in_propagate);
	void _update_texture_repeat_changed(bool in_propagate);
	void _propagate_texture_filter();
	void _propagate_texture_repeat();

	[[nodiscard]] const StringName *_instance_shader_parameter_get_remap(const StringName &in_name_arg) const;

	// register_members() split by topic. The order of these calls is the order scripts see.
	static void _bind_edit_methods();
	static void _bind_node_methods();
	static void _bind_draw_methods();
	static void _bind_query_methods();
	static void _bind_properties();
	static void _bind_constants();

protected:
	static void register_members();
	void _notification(int in_what);
	void _validate_property(PropertyInfo &in_property) const;

	// Instance shader parameters show up as properties of the item.
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
#ifdef TOOLS_ENABLED
	bool _property_can_revert(const StringName &in_name_arg) const;
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const;
#endif

	_FORCE_INLINE_ void _notify_transform() {
		_notify_transform(this);
		if (is_inside_stage() && !notify.blocked && notify.local) {
			notification(NOTIFICATION_LOCAL_TRANSFORM_CHANGED);
		}
	}
	void item_rect_changed(bool in_size_changed = true);
	void set_canvas_item_use_identity_transform(bool in_enable);
	virtual void _physics_interpolated_changed() override;

	virtual void _update_self_texture_filter(RenderingSystemEnums::CanvasItemTextureFilter in_texture_filter);
	virtual void _update_self_texture_repeat(RenderingSystemEnums::CanvasItemTextureRepeat in_texture_repeat);
	_FORCE_INLINE_ void set_hide_clip_children(bool in_value) { hide_clip_children = in_value; }

	ORBLIT_VIRTUAL0(_draw)

public:
	/* EDITING IN THE 2D EDITOR */

#ifdef DEBUG_ENABLED
	virtual void _edit_set_position(const Point2 &in_position) = 0;
	virtual Point2 _edit_get_position() const = 0;
	virtual void _edit_set_scale(const Size2 &in_scale) = 0;
	virtual Size2 _edit_get_scale() const = 0;

	// Each of these capabilities is off unless a subclass says otherwise.
	virtual bool _edit_use_rotation() const { return false; }
	virtual void _edit_set_rotation(real_t in_rotation) {}
	virtual real_t _edit_get_rotation() const { return 0.0; }
	virtual bool _edit_use_pivot() const { return false; }
	virtual void _edit_set_pivot(const Point2 &in_pivot) {}
	virtual Point2 _edit_get_pivot() const { return Point2(); }
	// A rect lets the editor resize the node, not only move it.
	virtual bool _edit_use_rect() const { return false; }
	virtual void _edit_set_rect(const Rect2 &in_rect_arg) {}
	virtual Rect2 _edit_get_rect() const { return Rect2(0, 0, 0, 0); }
	virtual Size2 _edit_get_minimum_size() const { return Size2(-1, -1); }

	// Undo stores whole states, so a subclass saves everything a drag can change.
	virtual void _edit_set_state(const Dictionary &in_state_arg) {}
	virtual Dictionary _edit_get_state() const { return Dictionary(); }

	virtual Transform2D _edit_get_transform() const;
	virtual bool _edit_is_selected_on_click(const Point2 &in_point, double in_tolerance) const;
#endif // DEBUG_ENABLED

	/* VISIBILITY */

	void set_visible(bool in_visible);
	void show();
	void hide();
	[[nodiscard]] bool is_visible() const {
		ERR_READ_THREAD_GUARD_V(false);
		return visible;
	}
	[[nodiscard]] bool is_visible_in_stage() const {
		ERR_READ_THREAD_GUARD_V(false);
		return visible && parent_visible_in_tree;
	}

	void set_visibility_layer(uint32_t in_visibility_layer);
	[[nodiscard]] uint32_t get_visibility_layer() const {
		ERR_READ_THREAD_GUARD_V(0);
		return visibility_layer;
	}
	void set_visibility_layer_bit(uint32_t in_visibility_layer, bool in_enable);
	[[nodiscard]] bool get_visibility_layer_bit(uint32_t in_visibility_layer) const;

	/* APPEARANCE */

	void set_modulate(const Color &in_modulate);
	[[nodiscard]] Color get_modulate() const {
		ERR_READ_THREAD_GUARD_V(Color());
		return modulate;
	}
	[[nodiscard]] Color get_modulate_in_tree() const;

	virtual void set_self_modulate(const Color &in_self_modulate);
	[[nodiscard]] Color get_self_modulate() const {
		ERR_READ_THREAD_GUARD_V(Color());
		return self_modulate;
	}

	virtual void set_light_mask(int in_light_mask);
	[[nodiscard]] int get_light_mask() const {
		ERR_READ_THREAD_GUARD_V(0);
		return light_mask;
	}

	void set_clip_children_mode(ClipChildrenMode in_clip_mode);
	[[nodiscard]] ClipChildrenMode get_clip_children_mode() const {
		ERR_READ_THREAD_GUARD_V(CLIP_CHILDREN_DISABLED);
		return clip_children_mode;
	}

	virtual void set_material(const Ref<Material> &in_material);
	[[nodiscard]] Ref<Material> get_material() const;
	virtual void set_use_parent_material(bool in_use_parent_material);
	[[nodiscard]] bool get_use_parent_material() const {
		ERR_READ_THREAD_GUARD_V(false);
		return use_parent_material;
	}

	void set_instance_shader_parameter(const StringName &in_name_arg, const Variant &in_value);
	[[nodiscard]] Variant get_instance_shader_parameter(const StringName &in_name_arg) const;

	/* DRAW ORDER */

	void update_draw_order();
	void move_to_front();

	virtual void set_z_index(int in_z);
	[[nodiscard]] int get_z_index() const {
		ERR_READ_THREAD_GUARD_V(0);
		return ordering.z_index;
	}
	[[nodiscard]] int get_effective_z_index() const;
	void set_z_as_relative(bool in_enabled);
	[[nodiscard]] bool is_z_relative() const {
		ERR_READ_THREAD_GUARD_V(false);
		return ordering.z_relative;
	}

	virtual void set_y_sort_enabled(bool in_enabled);
	[[nodiscard]] virtual bool is_y_sort_enabled() const {
		ERR_READ_THREAD_GUARD_V(false);
		return ordering.y_sort;
	}

	void set_draw_behind_parent(bool in_enable);
	[[nodiscard]] bool is_draw_behind_parent_enabled() const {
		ERR_READ_THREAD_GUARD_V(false);
		return ordering.behind_parent;
	}

	/* DRAWING */

	void queue_redraw();
	[[nodiscard]] static CanvasItem *get_current_item_drawn() { return current_item_drawn; }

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

	// These change how the draw calls after them land.
	void draw_set_transform(const Point2 &in_offset_arg, real_t in_rot = 0.0, const Size2 &in_scale = Size2(1.0, 1.0));
	void draw_set_transform_matrix(const Transform2D &in_matrix);
	void draw_animation_slice(double in_animation_length, double in_slice_begin, double in_slice_end, double in_offset_arg = 0);
	void draw_end_animation();

	/* HIERARCHY */

	void set_as_top_level(bool in_top_level);
	[[nodiscard]] bool is_set_as_top_level() const { return top_level; }
	[[nodiscard]] CanvasItem *get_parent_item() const;
	[[nodiscard]] CanvasItem *get_top_level() const;
	[[nodiscard]] _FORCE_INLINE_ RID get_canvas_item() const { return canvas_item; }

	/* TRANSFORMS */

	virtual Transform2D get_transform() const = 0;
	virtual Transform2D get_global_transform() const;
	virtual Transform2D get_global_transform_const() const;
	virtual Transform2D get_global_transform_with_canvas() const;
	virtual Transform2D get_screen_transform() const;
	Transform2D get_canvas_transform() const;
	Transform2D get_viewport_transform() const;
	void force_update_transform();

	void set_notify_transform(bool in_enable);
	[[nodiscard]] bool is_transform_notification_enabled() const {
		ERR_READ_THREAD_GUARD_V(false);
		return notify.global;
	}
	void set_notify_local_transform(bool in_enable);
	[[nodiscard]] bool is_local_transform_notification_enabled() const {
		ERR_READ_THREAD_GUARD_V(false);
		return notify.local;
	}
	void set_block_transform_notify(bool in_enable);
	[[nodiscard]] bool is_block_transform_notify_enabled() const {
		ERR_READ_THREAD_GUARD_V(false);
		return notify.blocked;
	}

	Vector2 get_global_mouse_position() const;
	Vector2 get_local_mouse_position() const;
	Vector2 make_canvas_position_local(const Vector2 &screen_point) const;
	RequiredResult<InputEvent> make_input_local(RequiredParam<InputEvent> in_event) const;

	/* RENDER TARGETS */

	[[nodiscard]] Rect2 get_viewport_rect() const;
	[[nodiscard]] RID get_viewport_rid() const;
	[[nodiscard]] RID get_canvas() const;
	[[nodiscard]] Ref<World2D> get_world_2d() const;
	[[nodiscard]] int get_canvas_layer() const;
	[[nodiscard]] ObjectID get_canvas_layer_instance_id() const;
	[[nodiscard]] CanvasLayer *get_canvas_layer_entity() const {
		ERR_READ_THREAD_GUARD_V(nullptr);
		return canvas_layer;
	}
	// The area a Control child anchors to.
	virtual Rect2 get_anchorable_rect() const { return Rect2(0, 0, 0, 0); }

	/* SAMPLING */

	virtual void set_texture_filter(TextureFilter in_texture_filter);
	[[nodiscard]] TextureFilter get_texture_filter() const {
		ERR_READ_THREAD_GUARD_V(TEXTURE_FILTER_NEAREST);
		return texture_filter;
	}
	[[nodiscard]] TextureFilter get_texture_filter_in_tree() const;

	virtual void set_texture_repeat(TextureRepeat in_texture_repeat);
	[[nodiscard]] TextureRepeat get_texture_repeat() const {
		ERR_READ_THREAD_GUARD_V(TEXTURE_REPEAT_DISABLED);
		return texture_repeat;
	}
	[[nodiscard]] TextureRepeat get_texture_repeat_in_tree() const;

	void set_oversampling_with_scale(OversamplingWithScale in_mode);
	[[nodiscard]] OversamplingWithScale get_oversampling_with_scale() const { return oversampling.mode; }

	virtual PackedStringArray get_configuration_warnings() const override;

	CanvasItem();
	~CanvasItem();
};

DECLARE_VARIANT_ENUM(CanvasItem::TextureFilter)
DECLARE_VARIANT_ENUM(CanvasItem::TextureRepeat)
DECLARE_VARIANT_ENUM(CanvasItem::ClipChildrenMode)
DECLARE_VARIANT_ENUM(CanvasItem::OversamplingWithScale)

// A texture with normal and specular maps, drawn by 2D lights.
class CanvasTexture : public Texture2D {
	ORBLIT_CLASS(CanvasTexture, Texture2D);
	OBJ_SAVE_TYPE(Texture2D); // Saves derived classes with common type so they can be interchanged.

	Ref<Texture2D> channels[3]; // Indexed by RenderingSystemEnums::CanvasTextureChannel.
	Color specular = Color(1, 1, 1, 1);
	real_t shininess = 1.0;
	CanvasItem::TextureFilter texture_filter = CanvasItem::TEXTURE_FILTER_PARENT_NODE;
	CanvasItem::TextureRepeat texture_repeat = CanvasItem::TEXTURE_REPEAT_PARENT_NODE;
	RID canvas_texture;

	void _set_channel(RenderingSystemEnums::CanvasTextureChannel in_channel, const Ref<Texture2D> &in_texture);
	void _push_shading_parameters();
	// The diffuse map decides the size and alpha of the whole texture.
	[[nodiscard]] const Ref<Texture2D> &_diffuse() const { return channels[RenderingSystemEnums::CANVAS_TEXTURE_CHANNEL_DIFFUSE]; }

protected:
	static void register_members();

public:
	void set_diffuse_texture(const Ref<Texture2D> &in_diffuse);
	[[nodiscard]] Ref<Texture2D> get_diffuse_texture() const { return _diffuse(); }
	void set_normal_texture(const Ref<Texture2D> &in_normal);
	[[nodiscard]] Ref<Texture2D> get_normal_texture() const { return channels[RenderingSystemEnums::CANVAS_TEXTURE_CHANNEL_NORMAL]; }
	void set_specular_texture(const Ref<Texture2D> &in_specular);
	[[nodiscard]] Ref<Texture2D> get_specular_texture() const { return channels[RenderingSystemEnums::CANVAS_TEXTURE_CHANNEL_SPECULAR]; }

	void set_specular_color(const Color &in_color);
	[[nodiscard]] Color get_specular_color() const { return specular; }
	void set_specular_shininess(real_t in_shininess);
	[[nodiscard]] real_t get_specular_shininess() const { return shininess; }

	void set_texture_filter(CanvasItem::TextureFilter in_filter);
	[[nodiscard]] CanvasItem::TextureFilter get_texture_filter() const { return texture_filter; }
	void set_texture_repeat(CanvasItem::TextureRepeat in_repeat);
	[[nodiscard]] CanvasItem::TextureRepeat get_texture_repeat() const { return texture_repeat; }

	virtual int get_width() const override;
	virtual int get_height() const override;
	virtual bool is_pixel_opaque(int in_x_arg, int in_y_arg) const override;
	virtual bool has_alpha() const override;
	virtual Ref<Image> get_image() const override;
	virtual RID get_rid() const override;

	CanvasTexture();
	~CanvasTexture();
};
