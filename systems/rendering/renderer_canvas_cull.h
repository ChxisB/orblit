/**************************************************************************/
/*  renderer_canvas_cull.h                                                */

#pragma once

#include "core/containers/paged_allocator.h"
#include "systems/rendering/instance_uniforms.h"
#include "systems/rendering/renderer_canvas_render.h"
#include "systems/rendering/renderer_viewport.h"
#include "systems/rendering/rendering_system_enums.h"
#include "systems/rendering/rendering_system_types.h"

class RendererCanvasCull {
	static void _dependency_changed(Dependency::DependencyChangedNotification in_notification, DependencyTracker *in_tracker);
	static void _dependency_deleted(const RID &in_dependency, DependencyTracker *in_tracker);

public:
	struct Item : public RendererCanvasRender::Item {
		RID parent; // canvas it belongs to
		RID self;
		List<Item *>::Element *E;
		int z_index;
		bool z_relative;
		bool sort_y;
		Color modulate;
		Color self_modulate;
		bool use_parent_material;
		int index;
		bool children_order_dirty;
		int ysort_children_count;
		Color ysort_modulate;
		Transform2D ysort_xform; // Relative to y-sorted subtree's root item (identity for such root). Its `origin.y` is used for sorting.
		int ysort_index;
		int ysort_parent_abs_z_index; // Absolute Z index of parent. Only populated and used when y-sorting.
		uint32_t visibility_layer = 0xffffffff;

		Vector<Item *> child_items;

		struct VisibilityNotifierData {
			Rect2 area;
			Callable enter_callable;
			Callable exit_callable;
			bool just_visible = false;
			uint64_t visible_in_frame = 0;
			SelfList<VisibilityNotifierData> visible_element;
			VisibilityNotifierData() :
					visible_element(this) {
			}
		};

		VisibilityNotifierData *visibility_notifier = nullptr;

		DependencyTracker dependency_tracker;
		InstanceUniforms instance_uniforms;
		SelfList<Item> update_item;

		bool update_dependencies = false;

		Item() :
				update_item(this) {
			children_order_dirty = true;
			E = nullptr;
			z_index = 0;
			modulate = Color(1, 1, 1, 1);
			self_modulate = Color(1, 1, 1, 1);
			sort_y = false;
			use_parent_material = false;
			z_relative = true;
			index = 0;
			ysort_children_count = -1;
			ysort_xform = Transform2D();
			ysort_index = 0;
			ysort_parent_abs_z_index = 0;

			dependency_tracker.userdata = this;
			dependency_tracker.changed_callback = &RendererCanvasCull::_dependency_changed;
			dependency_tracker.deleted_callback = &RendererCanvasCull::_dependency_deleted;
		}
	};

	void _item_queue_update(Item *in_item, bool in_update_dependencies);
	SelfList<Item>::List _item_update_list;

	struct ItemIndexSort {
		_FORCE_INLINE_ bool operator()(const Item *in_left_arg, const Item *in_right_arg) const {
			return in_left_arg->index < in_right_arg->index;
		}
	};

	struct ItemYSort {
		_FORCE_INLINE_ bool operator()(const Item *in_left_arg, const Item *in_right_arg) const {
			const real_t left_y = in_left_arg->ysort_xform.columns[2].y;
			const real_t right_y = in_right_arg->ysort_xform.columns[2].y;
			if (Math::is_equal_approx(left_y, right_y)) {
				return in_left_arg->ysort_index < in_right_arg->ysort_index;
			}

			return left_y < right_y;
		}
	};

	struct LightOccluderPolygon {
		bool active;
		Rect2 aabb;
		RenderingSystemEnums::CanvasOccluderPolygonCullMode cull_mode;
		RID occluder;
		HashSet<RendererCanvasRender::LightOccluderInstance *> owners;

		LightOccluderPolygon() {
			active = false;
			cull_mode = RenderingSystemEnums::CANVAS_OCCLUDER_POLYGON_CULL_DISABLED;
		}
	};

	RID_Owner<LightOccluderPolygon, true> canvas_light_occluder_polygon_owner;

	RID_Owner<RendererCanvasRender::LightOccluderInstance, true> canvas_light_occluder_owner;

	struct Canvas : public RendererViewport::CanvasBase {
		HashSet<RID> viewports;
		struct ChildItem {
			Item *item = nullptr;
			bool operator<(const ChildItem &in_item) const {
				return item->index < in_item.item->index;
			}
		};

		HashSet<RendererCanvasRender::Light *> lights;
		HashSet<RendererCanvasRender::Light *> directional_lights;

		HashSet<RendererCanvasRender::LightOccluderInstance *> occluders;

		bool children_order_dirty;
		Vector<ChildItem> child_items;
		Color modulate;
		RID parent;
		float parent_scale;

		int find_item(Item *in_item) {
			for (int i = 0; i < child_items.size(); i++) {
				if (child_items[i].item == in_item) {
					return i;
				}
			}
			return -1;
		}
		void erase_item(Item *in_item) {
			int idx = find_item(in_item);
			if (idx >= 0) {
				child_items.remove_at(idx);
			}
		}

		Canvas() {
			modulate = Color(1, 1, 1, 1);
			children_order_dirty = true;
			parent_scale = 1.0;
		}
	};

	mutable RID_Owner<Canvas, true> canvas_owner;
	RID_Owner<Item, true> canvas_item_owner{ 65536, 4194304 };
	RID_Owner<RendererCanvasRender::Light, true> canvas_light_owner;

	template <typename T>
	void _free_rids(T &in_owner, const char *in_type_arg);

	bool disable_scale;
	bool sdf_used = false;
	bool snapping_2d_transforms_to_pixel = false;

	bool debug_redraw = false;
	double debug_redraw_time = 0;
	Color debug_redraw_color;

	PagedAllocator<Item::VisibilityNotifierData> visibility_notifier_allocator;
	SelfList<Item::VisibilityNotifierData>::List visibility_notifier_list;

	_FORCE_INLINE_ void _attach_canvas_item_for_draw(Item *ci, Item *in_canvas_clip, RendererCanvasRender::Item **out_z_list, RendererCanvasRender::Item **out_z_last_list, const Transform2D &in_transform, const Rect2 &in_clip_rect, Rect2 in_global_rect, const Color &modulate, int in_z, RendererCanvasCull::Item *in_material_owner, bool in_use_canvas_group, RendererCanvasRender::Item *out_canvas_group_from);

private:
	void _render_canvas_item_tree(RID in_to_render_target, Canvas::ChildItem *in_child_items, int in_child_item_count, const Transform2D &in_transform, const Rect2 &in_clip_rect, const Color &in_modulate, RendererCanvasRender::Light *in_lights, RendererCanvasRender::Light *in_directional_lights, RenderingSystemEnums::CanvasItemTextureFilter in_default_filter, RenderingSystemEnums::CanvasItemTextureRepeat in_default_repeat, bool in_snap_2d_vertices_to_pixel, uint32_t in_canvas_cull_mask, RenderingSystemTypes::RenderInfo *out_render_info = nullptr);
	void _cull_canvas_item(Item *in_canvas_item, const Transform2D &in_parent_xform, const Rect2 &in_clip_rect, const Color &in_modulate, int in_z, RendererCanvasRender::Item **out_z_list, RendererCanvasRender::Item **out_z_last_list, Item *in_canvas_clip, Item *in_material_owner, bool in_is_already_y_sorted, uint32_t in_canvas_cull_mask, const Point2 &in_repeat_size, int in_repeat_times, RendererCanvasRender::Item *in_repeat_source_item);

	void _collect_ysort_children(RendererCanvasCull::Item *in_canvas_item, RendererCanvasCull::Item *in_material_owner, const Color &in_modulate, RendererCanvasCull::Item **out_items, int &out_index_arg, int &out_ysort_children_count, int in_z, uint32_t in_canvas_cull_mask);
	int _count_ysort_children(RendererCanvasCull::Item *in_canvas_item);
	void _mark_ysort_dirty(RendererCanvasCull::Item *ysort_owner);

	static constexpr int z_range = RenderingSystemEnums::CANVAS_ITEM_Z_MAX - RenderingSystemEnums::CANVAS_ITEM_Z_MIN + 1;

	RendererCanvasRender::Item **z_list;
	RendererCanvasRender::Item **z_last_list;

	Transform2D _current_camera_transform;

public:
	void render_canvas(RID in_render_target, Canvas *in_canvas, const Transform2D &in_transform, RendererCanvasRender::Light *in_lights, RendererCanvasRender::Light *in_directional_lights, const Rect2 &in_clip_rect, RenderingSystemEnums::CanvasItemTextureFilter in_default_filter, RenderingSystemEnums::CanvasItemTextureRepeat in_default_repeat, bool in_snap_2d_transforms_to_pixel, bool in_snap_2d_vertices_to_pixel, uint32_t in_canvas_cull_mask, RenderingSystemTypes::RenderInfo *out_render_info = nullptr);

	bool was_sdf_used();

	RID canvas_allocate();
	void canvas_initialize(RID in_rid);

	void canvas_set_item_mirroring(RID in_canvas, RID in_item, const Point2 &in_mirroring);
	void canvas_set_item_repeat(RID in_item, const Point2 &in_repeat_size, int in_repeat_times);
	void canvas_set_modulate(RID in_canvas, const Color &in_color);
	void canvas_set_parent(RID in_canvas, RID in_parent, float in_scale);
	void canvas_set_disable_scale(bool in_disable);

	RID canvas_item_allocate();
	void canvas_item_initialize(RID in_rid);

	void canvas_item_set_parent(RID in_item, RID in_parent);

	void canvas_item_set_visible(RID in_item, bool in_visible);
	void canvas_item_set_light_mask(RID in_item, int in_mask_arg);

	void canvas_item_set_visibility_layer(RID in_item, uint32_t in_layer);
	uint32_t canvas_item_get_visibility_layer(RID in_item);

	void canvas_item_set_transform(RID in_item, const Transform2D &in_transform);
	void canvas_item_set_clip(RID in_item, bool in_clip);
	void canvas_item_set_distance_field_mode(RID in_item, bool in_enable);
	void canvas_item_set_custom_rect(RID in_item, bool in_custom_rect, const Rect2 &in_rect_arg = Rect2());
	void canvas_item_set_modulate(RID in_item, const Color &in_color);
	void canvas_item_set_self_modulate(RID in_item, const Color &in_color);

	void canvas_item_set_draw_behind_parent(RID in_item, bool in_enable);
	void canvas_item_set_use_identity_transform(RID in_item, bool in_enable);

	void canvas_item_set_update_when_visible(RID in_item, bool in_update);

	float canvas_item_get_compensated_antialiasing_width(float in_width_arg) const;

	void canvas_item_add_line(RID in_item, const Point2 &in_from, const Point2 &in_to, const Color &in_color, float in_width_arg = -1.0, bool in_antialiased = false);
	void canvas_item_add_polyline(RID in_item, const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, float in_width_arg = -1.0, bool in_antialiased = false);
	void canvas_item_add_multiline(RID in_item, const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, float in_width_arg = -1.0, bool in_antialiased = false);
	void canvas_item_add_rect(RID in_item, const Rect2 &in_rect_arg, const Color &in_color, bool in_antialiased);
	void canvas_item_add_ellipse(RID in_item, const Point2 &in_pos_arg, float in_major, float in_minor, const Color &in_color, bool in_antialiased = false);
	void canvas_item_add_circle(RID in_item, const Point2 &in_pos_arg, float in_radius, const Color &in_color, bool in_antialiased);
	void canvas_item_add_texture_rect(RID in_item, const Rect2 &in_rect_arg, RID in_texture, bool in_tile = false, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false);
	void canvas_item_add_texture_rect_region(RID in_item, const Rect2 &in_rect_arg, RID in_texture, const Rect2 &in_src_rect, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false, bool in_clip_uv = false);
	void canvas_item_add_msdf_texture_rect_region(RID in_item, const Rect2 &in_rect_arg, RID in_texture, const Rect2 &in_src_rect, const Color &in_modulate = Color(1, 1, 1), int in_outline_size = 0, float in_px_range = 1.0, float in_scale = 1.0);
	void canvas_item_add_lcd_texture_rect_region(RID in_item, const Rect2 &in_rect_arg, RID in_texture, const Rect2 &in_src_rect, const Color &in_modulate = Color(1, 1, 1));
	void canvas_item_add_nine_patch(RID in_item, const Rect2 &in_rect_arg, const Rect2 &in_source, RID in_texture, const Vector2 &in_topleft, const Vector2 &in_bottomright, RenderingSystemEnums::NinePatchAxisMode in_x_axis_mode = RenderingSystemEnums::NINE_PATCH_STRETCH, RenderingSystemEnums::NinePatchAxisMode in_y_axis_mode = RenderingSystemEnums::NINE_PATCH_STRETCH, bool in_draw_center = true, const Color &in_modulate = Color(1, 1, 1));
	void canvas_item_add_primitive(RID in_item, const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, const Vector<Point2> &in_uvs, RID in_texture);
	void canvas_item_add_polygon(RID in_item, const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, const Vector<Point2> &in_uvs = Vector<Point2>(), RID in_texture = RID());
	void canvas_item_add_triangle_array(RID in_item, const Vector<int> &in_indices_arg, const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, const Vector<Point2> &in_uvs = Vector<Point2>(), const Vector<int> &in_bones = Vector<int>(), const Vector<float> &in_weights = Vector<float>(), RID in_texture = RID(), int in_count = -1);
	void canvas_item_add_mesh(RID in_item, const RID &in_mesh, const Transform2D &in_transform = Transform2D(), const Color &in_modulate = Color(1, 1, 1), RID in_texture = RID());
	void canvas_item_add_multimesh(RID in_item, RID in_mesh, RID in_texture = RID());
	void canvas_item_add_particles(RID in_item, RID in_particles, RID in_texture);
	void canvas_item_add_set_transform(RID in_item, const Transform2D &in_transform);
	void canvas_item_add_clip_ignore(RID in_item, bool in_ignore);
	void canvas_item_add_animation_slice(RID in_item, double in_animation_length, double in_slice_begin, double in_slice_end, double in_offset_arg);

	void canvas_item_set_sort_children_by_y(RID in_item, bool in_enable);
	void canvas_item_set_z_index(RID in_item, int in_z);
	void canvas_item_set_z_as_relative_to_parent(RID in_item, bool in_enable);
	void canvas_item_set_copy_to_backbuffer(RID in_item, bool in_enable, const Rect2 &in_rect_arg);
	void canvas_item_attach_skeleton(RID in_item, RID in_skeleton);

	void canvas_item_clear(RID in_item);
	void canvas_item_set_draw_index(RID in_item, int in_index);

	void canvas_item_set_material(RID in_item, RID in_material);

	void canvas_item_set_use_parent_material(RID in_item, bool in_enable);

	void canvas_item_set_instance_shader_parameter(RID in_item, const StringName &in_parameter, const Variant &in_value);
	void canvas_item_get_instance_shader_parameter_list(RID in_item, List<PropertyInfo> *in_parameters) const;
	Variant canvas_item_get_instance_shader_parameter(RID in_item, const StringName &in_parameter) const;
	Variant canvas_item_get_instance_shader_parameter_default_value(RID in_item, const StringName &in_parameter) const;

	void canvas_item_set_visibility_notifier(RID in_item, bool in_enable, const Rect2 &in_area, const Callable &in_enter_callable, const Callable &in_exit_callable);

	void canvas_item_set_canvas_group_mode(RID in_item, RenderingSystemEnums::CanvasGroupMode in_mode, float in_clear_margin = 5.0, bool in_fit_empty = false, float in_fit_margin = 0.0, bool in_blur_mipmaps = false);

	void canvas_item_set_debug_redraw(bool in_enabled);
	bool canvas_item_get_debug_redraw() const;

	void canvas_item_set_interpolated(RID in_item, bool in_interpolated);
	void canvas_item_reset_physics_interpolation(RID in_item);
	void canvas_item_transform_physics_interpolation(RID in_item, const Transform2D &in_transform);

	RID canvas_light_allocate();
	void canvas_light_initialize(RID in_rid);

	void update();

	void canvas_light_set_mode(RID in_light, RenderingSystemEnums::CanvasLightMode in_mode);
	void canvas_light_attach_to_canvas(RID in_light, RID in_canvas);
	void canvas_light_set_enabled(RID in_light, bool in_enabled);
	void canvas_light_set_texture_scale(RID in_light, float in_scale);
	void canvas_light_set_transform(RID in_light, const Transform2D &in_transform);
	void canvas_light_set_texture(RID in_light, RID in_texture);
	void canvas_light_set_texture_offset(RID in_light, const Vector2 &in_offset_arg);
	void canvas_light_set_color(RID in_light, const Color &in_color);
	void canvas_light_set_height(RID in_light, float in_height_arg);
	void canvas_light_set_energy(RID in_light, float in_energy);
	void canvas_light_set_z_range(RID in_light, int in_min_z, int in_max_z);
	void canvas_light_set_layer_range(RID in_light, int in_min_layer, int in_max_layer);
	void canvas_light_set_item_cull_mask(RID in_light, int in_mask_arg);
	void canvas_light_set_item_shadow_cull_mask(RID in_light, int in_mask_arg);
	void canvas_light_set_directional_distance(RID in_light, float in_distance);

	void canvas_light_set_blend_mode(RID in_light, RenderingSystemEnums::CanvasLightBlendMode in_mode);

	void canvas_light_set_shadow_enabled(RID in_light, bool in_enabled);
	void canvas_light_set_shadow_filter(RID in_light, RenderingSystemEnums::CanvasLightShadowFilter in_filter);
	void canvas_light_set_shadow_color(RID in_light, const Color &in_color);
	void canvas_light_set_shadow_smooth(RID in_light, float in_smooth);

	void canvas_light_set_interpolated(RID in_light, bool in_interpolated);
	void canvas_light_reset_physics_interpolation(RID in_light);
	void canvas_light_transform_physics_interpolation(RID in_light, const Transform2D &in_transform);

	RID canvas_light_occluder_allocate();
	void canvas_light_occluder_initialize(RID in_rid);

	void canvas_light_occluder_attach_to_canvas(RID in_occluder, RID in_canvas);
	void canvas_light_occluder_set_enabled(RID in_occluder, bool in_enabled);
	void canvas_light_occluder_set_polygon(RID in_occluder, RID in_polygon);
	void canvas_light_occluder_set_as_sdf_collision(RID in_occluder, bool in_enable);
	void canvas_light_occluder_set_transform(RID in_occluder, const Transform2D &in_xform);
	void canvas_light_occluder_set_light_mask(RID in_occluder, int in_mask_arg);

	void canvas_light_occluder_set_interpolated(RID in_occluder, bool in_interpolated);
	void canvas_light_occluder_reset_physics_interpolation(RID in_occluder);
	void canvas_light_occluder_transform_physics_interpolation(RID in_occluder, const Transform2D &in_transform);

	RID canvas_occluder_polygon_allocate();
	void canvas_occluder_polygon_initialize(RID in_rid);

	void canvas_occluder_polygon_set_shape(RID in_occluder_polygon, const Vector<Vector2> &in_shape, bool in_closed);

	void canvas_occluder_polygon_set_cull_mode(RID in_occluder_polygon, RenderingSystemEnums::CanvasOccluderPolygonCullMode in_mode);

	void canvas_set_shadow_texture_size(int in_size_arg);

	RID canvas_texture_allocate();
	void canvas_texture_initialize(RID in_rid);

	void canvas_texture_set_channel(RID in_canvas_texture, RenderingSystemEnums::CanvasTextureChannel in_channel, RID in_texture);
	void canvas_texture_set_shading_parameters(RID in_canvas_texture, const Color &in_base_color, float in_shininess);

	void canvas_texture_set_texture_filter(RID in_item, RenderingSystemEnums::CanvasItemTextureFilter in_filter);
	void canvas_texture_set_texture_repeat(RID in_item, RenderingSystemEnums::CanvasItemTextureRepeat in_repeat);

	void canvas_item_set_default_texture_filter(RID in_item, RenderingSystemEnums::CanvasItemTextureFilter in_filter);
	void canvas_item_set_default_texture_repeat(RID in_item, RenderingSystemEnums::CanvasItemTextureRepeat in_repeat);

	void update_visibility_notifiers();
	void update_dirty_items();

	void _update_dirty_item(Item *in_item);

	Rect2 _debug_canvas_item_get_rect(RID in_item);

	bool free(RID in_rid);

	void finalize();

	/* INTERPOLATION */

	void tick();
	void update_interpolation_tick(bool in_process = true);
	void set_physics_interpolation_enabled(bool in_enabled) { _interpolation_data.interpolation_enabled = in_enabled; }

	struct InterpolationData {
		void notify_free_canvas_item(RID in_rid, RendererCanvasCull::Item &out_canvas_item);
		void notify_free_canvas_light(RID in_rid, RendererCanvasRender::Light &out_canvas_light);
		void notify_free_canvas_light_occluder(RID in_rid, RendererCanvasRender::LightOccluderInstance &out_canvas_light_occluder);

		LocalVector<RID> canvas_item_transform_update_lists[2];
		LocalVector<RID> *canvas_item_transform_update_list_curr = &canvas_item_transform_update_lists[0];
		LocalVector<RID> *canvas_item_transform_update_list_prev = &canvas_item_transform_update_lists[1];

		LocalVector<RID> canvas_light_transform_update_lists[2];
		LocalVector<RID> *canvas_light_transform_update_list_curr = &canvas_light_transform_update_lists[0];
		LocalVector<RID> *canvas_light_transform_update_list_prev = &canvas_light_transform_update_lists[1];

		LocalVector<RID> canvas_light_occluder_transform_update_lists[2];
		LocalVector<RID> *canvas_light_occluder_transform_update_list_curr = &canvas_light_occluder_transform_update_lists[0];
		LocalVector<RID> *canvas_light_occluder_transform_update_list_prev = &canvas_light_occluder_transform_update_lists[1];

		bool interpolation_enabled = false;
	} _interpolation_data;

	RendererCanvasCull();
	~RendererCanvasCull();
};
