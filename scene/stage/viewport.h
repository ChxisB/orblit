/**************************************************************************/
/*  viewport.h                                                            */

#pragma once

#include "scene/resources/texture.h"
#include "scene/stage/entity.h"
#include "systems/display/display_system_enums.h"
#include "systems/rendering/rendering_system_enums.h"

class AudioListener2D;
class AudioStream;
class AudioStreamPlayer;
class Camera2D;
class CanvasItem;
class CanvasLayer;
class CollisionObject2D;
class Control;
class InputEventGesture;
class InputEventMouse;
class InputEventMouseButton;
class InputEventMouseMotion;
class InputEventScreenDrag;
class InputEventScreenTouch;
class Label;
class PhysicsDirectSpaceState2D;
class StageTimer;
class StyleBoxFlat;
class SubViewportContainer;
class Viewport;
class Window;
class World2D;

#ifndef SPATIAL_DISABLED
class AudioListener3D;
class Camera3D;
class CollisionObject3D;
class World3D;
#endif // SPATIAL_DISABLED

class ViewportTexture : public Texture2D {
	ORBLIT_CLASS(ViewportTexture, Texture2D);

	EntityPath path;

	friend class Viewport;
	Viewport *vp = nullptr;
	bool vp_pending = false;
	bool vp_changed = false;

	void _setup_local_to_scene(const Entity *in_loc_scene);
	void _leave_viewport();
	void _err_print_viewport_not_set() const;

	mutable RID proxy_ph;
	mutable RID proxy;

protected:
	static void register_members();

	virtual void reset_local_to_scene() override;

public:
	void set_viewport_path_in_scene(const EntityPath &in_path);
	EntityPath get_viewport_path_in_scene() const;

	virtual void setup_local_to_scene() override;

	virtual int get_width() const override;
	virtual int get_height() const override;
	virtual Size2 get_size() const override;
	virtual RID get_rid() const override;

	virtual bool has_alpha() const override;

	virtual Ref<Image> get_image() const override;

	ViewportTexture();
	~ViewportTexture();
};

class Viewport : public Entity {
	ORBLIT_CLASS(Viewport, Entity);

public:
	enum Scaling3DMode {
		SCALING_3D_MODE_BILINEAR,
		SCALING_3D_MODE_FSR,
		SCALING_3D_MODE_FSR2,
		SCALING_3D_MODE_METALFX_SPATIAL,
		SCALING_3D_MODE_METALFX_TEMPORAL,
		SCALING_3D_MODE_NEAREST,
		SCALING_3D_MODE_MAX
	};

	enum PositionalShadowAtlasQuadrantSubdiv {
		SHADOW_ATLAS_QUADRANT_SUBDIV_DISABLED,
		SHADOW_ATLAS_QUADRANT_SUBDIV_1,
		SHADOW_ATLAS_QUADRANT_SUBDIV_4,
		SHADOW_ATLAS_QUADRANT_SUBDIV_16,
		SHADOW_ATLAS_QUADRANT_SUBDIV_64,
		SHADOW_ATLAS_QUADRANT_SUBDIV_256,
		SHADOW_ATLAS_QUADRANT_SUBDIV_1024,
		SHADOW_ATLAS_QUADRANT_SUBDIV_MAX,
	};

	enum MSAA {
		MSAA_DISABLED,
		MSAA_2X,
		MSAA_4X,
		MSAA_8X,
		// 16x MSAA is not supported due to its high cost and driver bugs.
		MSAA_MAX
	};

	enum AnisotropicFiltering {
		ANISOTROPY_DISABLED,
		ANISOTROPY_2X,
		ANISOTROPY_4X,
		ANISOTROPY_8X,
		ANISOTROPY_16X,
		ANISOTROPY_MAX
	};

	enum ScreenSpaceAA {
		SCREEN_SPACE_AA_DISABLED,
		SCREEN_SPACE_AA_FXAA,
		SCREEN_SPACE_AA_SMAA,
		SCREEN_SPACE_AA_MAX
	};

	enum RenderInfo {
		RENDER_INFO_OBJECTS_IN_FRAME,
		RENDER_INFO_PRIMITIVES_IN_FRAME,
		RENDER_INFO_DRAW_CALLS_IN_FRAME,
		RENDER_INFO_MAX
	};

	enum RenderInfoType {
		RENDER_INFO_TYPE_VISIBLE,
		RENDER_INFO_TYPE_SHADOW,
		RENDER_INFO_TYPE_CANVAS,
		RENDER_INFO_TYPE_MAX
	};

	enum DebugDraw {
		DEBUG_DRAW_DISABLED,
		DEBUG_DRAW_UNSHADED,
		DEBUG_DRAW_LIGHTING,
		DEBUG_DRAW_OVERDRAW,
		DEBUG_DRAW_WIREFRAME,
		DEBUG_DRAW_NORMAL_BUFFER,
		DEBUG_DRAW_VOXEL_GI_ALBEDO,
		DEBUG_DRAW_VOXEL_GI_LIGHTING,
		DEBUG_DRAW_VOXEL_GI_EMISSION,
		DEBUG_DRAW_SHADOW_ATLAS,
		DEBUG_DRAW_DIRECTIONAL_SHADOW_ATLAS,
		DEBUG_DRAW_SCENE_LUMINANCE,
		DEBUG_DRAW_SSAO,
		DEBUG_DRAW_SSIL,
		DEBUG_DRAW_PSSM_SPLITS,
		DEBUG_DRAW_DECAL_ATLAS,
		DEBUG_DRAW_SDFGI,
		DEBUG_DRAW_SDFGI_PROBES,
		DEBUG_DRAW_GI_BUFFER,
		DEBUG_DRAW_DISABLE_LOD,
		DEBUG_DRAW_CLUSTER_OMNI_LIGHTS,
		DEBUG_DRAW_CLUSTER_SPOT_LIGHTS,
		DEBUG_DRAW_CLUSTER_DECALS,
		DEBUG_DRAW_CLUSTER_REFLECTION_PROBES,
		DEBUG_DRAW_OCCLUDERS,
		DEBUG_DRAW_MOTION_VECTORS,
		DEBUG_DRAW_INTERNAL_BUFFER,
		DEBUG_DRAW_CLUSTER_AREA_LIGHTS,
		DEBUG_DRAW_AREA_LIGHT_ATLAS,
	};

	enum DefaultCanvasItemTextureFilter {
		DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_NEAREST,
		DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_LINEAR,
		DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS,
		DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS,
		DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_PARENT_NODE,
		DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_MAX
	};

	enum DefaultCanvasItemTextureRepeat {
		DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_DISABLED,
		DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_ENABLED,
		DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_MIRROR,
		DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_PARENT_NODE,
		DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_MAX,
	};

	enum SDFOversize {
		SDF_OVERSIZE_100_PERCENT,
		SDF_OVERSIZE_120_PERCENT,
		SDF_OVERSIZE_150_PERCENT,
		SDF_OVERSIZE_200_PERCENT,
		SDF_OVERSIZE_MAX
	};

	enum SDFScale {
		SDF_SCALE_100_PERCENT,
		SDF_SCALE_50_PERCENT,
		SDF_SCALE_25_PERCENT,
		SDF_SCALE_MAX
	};

	enum {
		SUBWINDOW_CANVAS_LAYER = 1024
	};

	enum VRSMode {
		VRS_DISABLED,
		VRS_TEXTURE,
		VRS_XR,
		VRS_MAX
	};

	enum VRSUpdateMode {
		VRS_UPDATE_DISABLED,
		VRS_UPDATE_ONCE,
		VRS_UPDATE_ALWAYS,
		VRS_UPDATE_MAX
	};

private:
	friend class ViewportTexture;

	Viewport *parent = nullptr;
	Viewport *gui_parent = nullptr; // Whose gui.tooltip_popup it is.

	HashSet<CanvasLayer *> canvas_layers;

	bool use_font_oversampling = true;
	float font_oversampling = 1.0;
	float font_oversampling_override = 0.0;

	RID viewport;
	RID current_canvas;
	RID subwindow_canvas;

	Transform2D canvas_transform;
	Transform2D global_canvas_transform;
	Transform2D stretch_transform;

	Size2i size = Size2i(512, 512);
	int view_count = 1;
	Size2 size_2d_override;
	bool size_allocated = false;

	RID contact_2d_debug;
	RID contact_3d_debug_multimesh;
	RID contact_3d_debug_instance;

	bool transparent_bg = false;
	bool use_hdr_2d = false;

	bool snap_controls_to_pixels = true;
	bool snap_2d_transforms_to_pixel = false;
	bool snap_2d_vertices_to_pixel = false;

#if !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)
	bool physics_object_picking = false;
	bool physics_object_picking_sort = false;
	bool physics_object_picking_first_only = false;
	List<Ref<InputEvent>> physics_picking_events;
	ObjectID physics_object_capture;
	ObjectID physics_object_over;
	Transform3D physics_last_object_transform;
	Transform3D physics_last_camera_transform;
	ObjectID physics_last_id;
#endif // !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)

	bool handle_input_locally = true;
	bool local_input_handled = false;
	bool propagate_shortcuts_to_parent = false;
	bool shortcut_use_focus_owner = true;

	Ref<World2D> world_2d;

	StringName input_group;
	StringName shortcut_input_group;
	StringName unhandled_input_group;
	StringName unhandled_key_input_group;

	void _update_audio_listener_2d();

	bool disable_spatial = false;

	static void _propagate_drag_notification(Entity *in_node_arg, int in_what);

	void _update_global_transform();

	RID texture_rid;

	DebugDraw debug_draw = DEBUG_DRAW_DISABLED;

	int positional_shadow_atlas_size = 2048;
	bool positional_shadow_atlas_16_bits = true;
	PositionalShadowAtlasQuadrantSubdiv positional_shadow_atlas_quadrant_subdiv[4];

	MSAA msaa_2d = MSAA_DISABLED;
	MSAA msaa_3d = MSAA_DISABLED;
	ScreenSpaceAA screen_space_aa = SCREEN_SPACE_AA_DISABLED;
	bool use_taa = false;

	Scaling3DMode scaling_3d_mode = SCALING_3D_MODE_BILINEAR;
	float scaling_3d_scale = 1.0;
	int scaling_3d_target_fps = 0;
	float scaling_3d_min_scale = 0.5;
	float fsr_sharpness = 0.2f;
	float texture_mipmap_bias = 0.0f;
	AnisotropicFiltering anisotropic_filtering_level = ANISOTROPY_4X;
	bool use_debanding = false;
	float mesh_lod_threshold = 1.0;
	bool use_occlusion_culling = false;

	Ref<ViewportTexture> default_texture;
	HashSet<ViewportTexture *> viewport_textures;

	void _update_viewport_path();

	bool _can_hide_focus_state();
	void _on_settings_changed();

	SDFOversize sdf_oversize = SDF_OVERSIZE_120_PERCENT;
	SDFScale sdf_scale = SDF_SCALE_50_PERCENT;

	uint32_t canvas_cull_mask = 0xffffffff; // by default show everything

	enum SubWindowDrag {
		SUB_WINDOW_DRAG_DISABLED,
		SUB_WINDOW_DRAG_MOVE,
		SUB_WINDOW_DRAG_CLOSE,
		SUB_WINDOW_DRAG_RESIZE,
	};

	enum SubWindowResize {
		SUB_WINDOW_RESIZE_DISABLED,
		SUB_WINDOW_RESIZE_TOP_LEFT,
		SUB_WINDOW_RESIZE_TOP,
		SUB_WINDOW_RESIZE_TOP_RIGHT,
		SUB_WINDOW_RESIZE_LEFT,
		SUB_WINDOW_RESIZE_RIGHT,
		SUB_WINDOW_RESIZE_BOTTOM_LEFT,
		SUB_WINDOW_RESIZE_BOTTOM,
		SUB_WINDOW_RESIZE_BOTTOM_RIGHT,
		SUB_WINDOW_RESIZE_MAX
	};

	struct SubWindow {
		Window *window = nullptr;
		RID canvas_item;
		Rect2i parent_safe_rect;
	};

	// VRS
	VRSMode vrs_mode = VRS_DISABLED;
	VRSUpdateMode vrs_update_mode = VRS_UPDATE_ONCE;
	Ref<Texture2D> vrs_texture;

	struct GUI {
		bool mouse_in_viewport = false;
		HashMap<int, ObjectID> touch_focus;
		Control *mouse_focus = nullptr;
		Control *mouse_click_grabber = nullptr;
		BitField<MouseButtonMask> mouse_focus_mask = MouseButtonMask::NONE;
		Control *key_focus = nullptr;
		bool hide_focus = false;
		ObjectID mouse_over;
		LocalVector<ObjectID> mouse_over_hierarchy;
		bool sending_mouse_enter_exit_notifications = false;
		Window *subwindow_over = nullptr; // mouse_over and subwindow_over are mutually exclusive. At all times at least one of them is nullptr.
		Window *windowmanager_window_over = nullptr; // Only used in root Viewport.
		Control *drag_mouse_over = nullptr;
		Control *tooltip_control = nullptr;
		Window *tooltip_popup = nullptr;
		Label *tooltip_label = nullptr;
		String tooltip_text;
		Point2 tooltip_pos;
		Point2 last_mouse_pos;
		Point2 drag_accum;
		bool drag_attempted = false;
		Variant drag_data; // Only used in root-Viewport and SubViewports, that are not children of a SubViewportContainer.
		ObjectID drag_preview_id;
		String drag_description;
		Ref<StageTimer> tooltip_timer;
		double tooltip_delay = 0.0;
		bool roots_order_dirty = false;
		List<Control *> roots;
		HashSet<ObjectID> canvas_parents_with_dirty_order;
		int canvas_sort_index = 0; //for sorting items with canvas as root
		bool dragging = false; // Is true in the viewport in which dragging started while dragging is active.
		bool global_dragging = false; // Is true while dragging is active. Only used in root-Viewport and SubViewports that are not children of a SubViewportContainer.
		bool drag_successful = false;
		Control *target_control = nullptr; // Control that the mouse is over in the innermost nested Viewport. Only used in root-Viewport and SubViewports, that are not children of a SubViewportContainer.
		bool embed_subwindows_hint = false;
		int drag_threshold = 10;

		Window *subwindow_focused = nullptr;
		Window *currently_dragged_subwindow = nullptr;
		SubWindowDrag subwindow_drag = SUB_WINDOW_DRAG_DISABLED;
		Vector2 subwindow_drag_from;
		Vector2 subwindow_drag_pos;
		Rect2i subwindow_drag_close_rect;
		bool subwindow_drag_close_inside = false;
		SubWindowResize subwindow_resize_mode;
		Rect2i subwindow_resize_from_rect;

		Vector<SubWindow> sub_windows; // Don't obtain references or pointers to the elements, as their location can change.
	} gui;

	DefaultCanvasItemTextureFilter default_canvas_item_texture_filter = DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_LINEAR;
	mutable RenderingSystemEnums::CanvasItemTextureFilter default_canvas_item_texture_filter_cache = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR;
	void _refresh_texture_filter_cache() const;

	DefaultCanvasItemTextureRepeat default_canvas_item_texture_repeat = DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_DISABLED;
	mutable RenderingSystemEnums::CanvasItemTextureRepeat default_canvas_item_texture_repeat_cache = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED;
	void _refresh_texture_repeat_cache() const;

	bool disable_input = false;
	bool disable_input_override = false;

	void _gui_call_input(Control *in_control, const Ref<InputEvent> &in_input);

	void _gui_sort_roots();
	Control *_gui_find_control_at_pos(CanvasItem *in_node_arg, const Point2 &in_global, const Transform2D &in_xform);

	void _gui_input_event(Ref<InputEvent> in_event);
	void _perform_drop(Control *in_control = nullptr);
	void _gui_cleanup_internal_state(Ref<InputEvent> in_event);

	void _push_shortcut_input_internal(const Ref<InputEvent> &in_event);
	void _push_unhandled_input_internal(const Ref<InputEvent> &in_event);

	Ref<InputEvent> _make_input_local(const Ref<InputEvent> &ev);

	friend class Control;

	List<Control *>::Element *_gui_add_root_control(Control *in_control);

	void _gui_remove_root_control(List<Control *>::Element *RI);

	String _gui_get_tooltip(Control *in_control, const Vector2 &in_pos_arg, Control **out_tooltip_owner = nullptr);
	void _gui_cancel_tooltip();
	void _gui_show_tooltip();
	Rect2 _gui_tooltip_rect_at_cursor(const Size2 &in_size_arg, const Rect2i &in_visible, real_t in_scale) const;
	Rect2 _gui_tooltip_rect_pointing(Control *in_owner, const Size2 &in_size_arg, const Rect2i &in_visible, const Ref<StyleBoxFlat> &in_style);

	void _gui_remove_control(Control *in_control);
	void _gui_hide_control(Control *in_control);
	void _gui_update_mouse_over();

	void _gui_force_drag_start();
	void _gui_force_drag_cancel();
	void _gui_force_drag(Control *in_base, const Variant &in_data_arg, Control *in_control);
	void _gui_set_drag_preview(Control *in_base, Control *in_control);
	Control *_gui_get_drag_preview();

	void _gui_remove_focus_for_window(Entity *in_window_arg);
	void _gui_unfocus_control(Control *in_control);
	bool _gui_control_has_focus(const Control *in_control, bool in_ignore_hidden_focus = false);
	void _gui_control_grab_focus(Control *in_control, bool in_hide_focus = false);
	void _gui_grab_click_focus(Control *in_control);
	void _post_gui_grab_click_focus();
	void _gui_accept_event();

	bool _gui_drop(Control *in_at_control, Point2 in_at_pos, bool in_just_check);

	// Steps of the embedded window functions.
	void _sub_window_create_canvas();
	void _sub_window_raise(Window *in_window_arg);
	void _sub_window_raise_on_top_windows();
	void _sub_window_raise_exclusive_children();
	void _sub_window_draw_frame(Window *in_window_arg, const RID &in_item, const Rect2i &in_rect_arg);
	void _sub_window_draw_title(Window *in_window_arg, const RID &in_item, const Rect2i &in_rect_arg, real_t in_space);
	void _sub_window_draw_content(Window *in_window_arg, const RID &in_item, const Rect2i &in_rect_arg);
	void _sub_window_refocus(Window *in_window_arg);
	void _sub_window_release_focus();
	void _sub_window_announce_focus_loss();
	void _sub_window_pass_focus_on(Window *in_window_arg);
	void _sub_window_handle_press(const Ref<InputEvent> &in_event);
	bool _try_press_subwindow(Window *in_window_arg, const Point2 &in_mouse);
	bool _try_press_title_bar(Window *in_window_arg, const Point2 &in_mouse, const Rect2i &in_rect_arg);
	bool _try_press_resize_edge(Window *in_window_arg, const Point2 &in_mouse, const Rect2i &in_rect_arg);
	bool _try_show_resize_cursor(const Ref<InputEvent> &in_event);
	bool _try_drive_subwindow_drag(const Ref<InputEvent> &in_event);
	void _continue_subwindow_drag(const Vector2 &in_mouse);
	void _finish_subwindow_drag(const Point2 &in_mouse);
	void _move_dragged_subwindow(const Vector2 &in_mouse);
	void _resize_dragged_subwindow(const Vector2 &in_mouse);
	void _sub_window_send_input(Window *in_window_arg, const Ref<InputEvent> &in_event);
	bool _try_send_to_unfocusable_subwindow(const Ref<InputEvent> &in_event);
	void _keep_sub_windows_inside();

	// Stage entry and exit.
	void _enter_viewport_stage();
	void _exit_viewport_stage();
	void _make_first_3d_current();
	void _create_contact_debug_2d();
	void _create_contact_debug_3d();
	void _draw_contact_debug_2d();
	void _draw_contact_debug_3d();
	void _free_contact_debug();

	// Child window queries.
	bool _embeds_descendant_of(const Entity *in_ancestor) const;
	bool _has_window_shown_elsewhere() const;
	void _queue_sub_window_updates();

	// Construction and size.
	void _init_default_texture();
	void _init_shadow_atlas();
	void _init_input_group_names();
	void _apply_project_scaling_settings();
	float _get_oversampling_for(bool in_stretches, const Size2 &in_scale) const;
	void _set_font_oversampling(float in_oversampling);

	// Pointer input to controls.
	void _gui_press_mouse(const Ref<InputEventMouseButton> &in_button);
	void _gui_release_mouse(const Ref<InputEventMouseButton> &in_button);
	bool _try_take_mouse_focus(const Ref<InputEventMouseButton> &in_button);
	void _focus_clicked_control(Control *in_control);
	void _gui_handle_motion(const Ref<InputEventMouseMotion> &in_motion);
	void _deliver_motion(Control *in_over, const Ref<InputEventMouseMotion> &in_motion, DisplaySystemEnums::CursorShape &io_cursor);
	DisplaySystemEnums::CursorShape _get_cursor_shape_at(Control *in_control, Point2 in_local) const;
	bool _try_keep_tooltip(Control *in_over, const Point2 &in_mouse);
	void _schedule_tooltip(Control *in_over, const Point2 &in_local);
	bool _try_deliver_touch_input(const Ref<InputEvent> &in_event);
	bool _try_deliver_touch(const Ref<InputEventScreenTouch> &in_touch);
	bool _try_deliver_gesture(const Ref<InputEventGesture> &in_gesture);
	bool _try_deliver_screen_drag(const Ref<InputEventScreenDrag> &in_drag);

	// Drag and drop.
	void _start_drag_if_far_enough(const Ref<InputEventMouseMotion> &in_motion, Viewport *in_section_root);
	void _ask_for_drag_data(const Point2 &in_origin, Viewport *in_section_root);
	bool _try_take_drag_data(Control *in_control, const Point2 &in_origin, Viewport *in_section_root);
	void _move_drag(const Point2 &in_mouse, const Viewport *in_section_root, DisplaySystemEnums::CursorShape &io_cursor);
	void _delete_drag_preview();

	// Actions and keyboard focus.
	void _gui_handle_action(const Ref<InputEvent> &in_event);
	bool _try_cancel_with_escape(const Ref<InputEvent> &in_event);
	Control *_find_first_root_control() const;
	void _navigate_focus(Control *in_from, const Ref<InputEvent> &in_event);

	// Hit testing and hover.
	Control *_gui_find_control_in_children(CanvasItem *in_node_arg, const Point2 &in_global, const Transform2D &in_xform);
	bool _gui_takes_point(const Control *in_control, const Point2 &in_local);
	struct HoverChange;
	void _plan_hover_change(CanvasItem *in_over, HoverChange &out_change) const;
	void _send_hover_change(CanvasItem *in_over, const HoverChange &in_change);
	void _forget_hover_of(Control *in_control);
	bool _try_move_hover(Control *in_over);
	Control *_collect_hover_chain(Control *in_over, LocalVector<ObjectID> &out_entering) const;
	void _enter_hover(const ObjectID &in_over, const LocalVector<ObjectID> &in_entering);
	void _exit_hover_above(const Control *in_until_control);
	void _update_mouse_over_inside(SubViewportContainer *in_container, const Point2 &in_point, bool in_entered);
	void _leave_inner_viewports(const SubViewportContainer *in_container);
	Window *_find_subwindow_at(const Point2 &in_point) const;
	void _hover_subwindow(Window *in_window_arg, const Point2 &in_point);
	void _leave_subwindow_over();

	// Tooltip popup.
	Label *_make_tooltip_label(const Control *in_owner) const;
	void _build_tooltip_popup(Control *in_owner, Control *in_content);
	void _place_tooltip_popup(Control *in_owner);

	// Handled state and shortcuts.
	void _reset_input_handled();
	Viewport *_get_shortcut_parent(const Ref<InputEvent> &in_event) const;

#if !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)
	struct PickEvent;
	bool _is_rendering_stereo() const;
	bool _needs_passive_hover() const;
	Ref<InputEvent> _make_passive_hover_event() const;
	void _drain_picking_events();
#endif // !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)
#ifndef PHYSICS_PLANAR_DISABLED
	void _pick_2d(PhysicsDirectSpaceState2D *in_space, const PickEvent &in_pick);
	void _pick_canvas_2d(PhysicsDirectSpaceState2D *in_space, const CanvasLayer *in_layer, const PickEvent &in_pick, uint64_t in_frame);
	void _mark_hover_2d(CollisionObject2D *in_object, const ObjectID &in_id, int in_shape, uint64_t in_frame);
#endif // PHYSICS_PLANAR_DISABLED
#ifndef PHYSICS_SPATIAL_DISABLED
	struct Pick3D;
	void _pick_3d(const PickEvent &in_pick, Pick3D &io_state);
	void _update_pick_capture(CollisionObject3D *in_captured, const PickEvent &in_pick, Pick3D &io_state);
	void _repeat_pick_3d(const PickEvent &in_pick, Pick3D &io_state);
	void _ray_pick_3d(const PickEvent &in_pick, CollisionObject3D *in_captured, Pick3D &io_state);
	void _capture_on_press(const CollisionObject3D *in_object, const PickEvent &in_pick, const ObjectID &in_id);
	void _move_physics_object_over(CollisionObject3D *in_object, const ObjectID &in_id);
#endif // PHYSICS_SPATIAL_DISABLED

	friend class CanvasLayer;
	void _canvas_layer_add(CanvasLayer *in_canvas_layer);
	void _canvas_layer_remove(CanvasLayer *in_canvas_layer);

	void _drop_mouse_over(Control *in_until_control = nullptr);
	void _drop_mouse_focus();
	void _drop_physics_mouseover(bool in_paused_only = false);

	void _update_canvas_items(Entity *in_node_arg);

	friend class Window;

	void _sub_window_update_order();
	void _sub_window_register(Window *in_window_arg);
	void _sub_window_update(Window *in_window_arg);
	void _sub_window_grab_focus(Window *in_window_arg);
	void _sub_window_remove(Window *in_window_arg);
	int _sub_window_find(Window *in_window_arg) const;
	bool _sub_windows_forward_input(const Ref<InputEvent> &in_event);
	SubWindowResize _sub_window_get_resize_margin(Window *in_subwindow, const Point2 &in_point);

	void _update_mouse_over(const Ref<InputEventMouse> &in_mm_arg);
	virtual void _update_mouse_over(Vector2 in_pos_arg);
	virtual void _mouse_leave_viewport();

	virtual bool _can_consume_input_events() const { return true; }
	uint64_t event_count = 0;

	void _process_dirty_canvas_parent_orders();
	void _propagate_world_2d_changed(Entity *in_node_arg);

	void _window_start_drag(Window *in_window_arg);
	void _window_start_resize(SubWindowResize in_edge, Window *in_window_arg);

protected:
	bool _set_size(const Size2i &in_size_arg, const int in_view_count, const Size2 &in_size_2d_override, bool in_allocated);
	void _check_xr_size();

	Size2i _get_size() const;
	Size2 _get_size_2d_override() const;
	int _get_view_count() const;
	bool _is_size_allocated() const;

	void _notification(int in_what);
#if !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)
	void _process_picking();
#endif // !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

public:
	void canvas_parent_mark_dirty(Entity *in_node_arg);
	void canvas_item_top_level_changed();

	uint64_t get_processed_events_count() const { return event_count; }

	void cancel_tooltip();
	void show_tooltip(Control *in_control);

	void update_canvas_items();

	Rect2 get_visible_rect() const;
	RID get_viewport_rid() const;

	void set_world_2d(const Ref<World2D> &in_world_2d);
	Ref<World2D> get_world_2d() const;
	Ref<World2D> find_world_2d() const;

	void set_canvas_transform(const Transform2D &in_transform);
	Transform2D get_canvas_transform() const;

	void set_global_canvas_transform(const Transform2D &in_transform);
	Transform2D get_global_canvas_transform() const;

	Transform2D get_stretch_transform() const;
	virtual Transform2D get_final_transform() const;

	void gui_set_root_order_dirty();

	void set_transparent_background(bool in_enable);
	bool has_transparent_background() const;

	void set_use_hdr_2d(bool in_enable);
	bool is_using_hdr_2d() const;

	Ref<ViewportTexture> get_texture() const;

	void set_positional_shadow_atlas_size(int in_size_arg);
	int get_positional_shadow_atlas_size() const;

	void set_positional_shadow_atlas_16_bits(bool in_16_bits);
	bool get_positional_shadow_atlas_16_bits() const;

	void set_positional_shadow_atlas_quadrant_subdiv(int in_quadrant, PositionalShadowAtlasQuadrantSubdiv in_subdiv);
	PositionalShadowAtlasQuadrantSubdiv get_positional_shadow_atlas_quadrant_subdiv(int in_quadrant) const;

	void set_msaa_2d(MSAA in_msaa);
	MSAA get_msaa_2d() const;

	void set_msaa_3d(MSAA in_msaa);
	MSAA get_msaa_3d() const;

	void set_screen_space_aa(ScreenSpaceAA in_screen_space_aa);
	ScreenSpaceAA get_screen_space_aa() const;

	void set_use_taa(bool in_use_taa);
	bool is_using_taa() const;

	void set_use_oversampling(bool in_oversampling);
	bool is_using_oversampling() const;

	void set_oversampling_override(float in_oversampling);
	float get_oversampling_override() const;

	float get_oversampling() const { return font_oversampling; }

	void set_scaling_3d_mode(Scaling3DMode in_scaling_3d_mode);
	Scaling3DMode get_scaling_3d_mode() const;

	void set_scaling_3d_scale(float in_scaling_3d_scale);
	float get_scaling_3d_scale() const;

	void set_scaling_3d_target_fps(int in_target_fps);
	int get_scaling_3d_target_fps() const;

	void set_scaling_3d_min_scale(float in_min_scale);
	float get_scaling_3d_min_scale() const;

	void set_fsr_sharpness(float in_fsr_sharpness);
	float get_fsr_sharpness() const;

	void set_texture_mipmap_bias(float in_texture_mipmap_bias);
	float get_texture_mipmap_bias() const;

	void set_anisotropic_filtering_level(AnisotropicFiltering in_anisotropic_filtering_level);
	AnisotropicFiltering get_anisotropic_filtering_level() const;

	void set_use_debanding(bool in_use_debanding);
	bool is_using_debanding() const;

	void set_mesh_lod_threshold(float in_pixels);
	float get_mesh_lod_threshold() const;

	void set_use_occlusion_culling(bool in_us_occlusion_culling);
	bool is_using_occlusion_culling() const;

	Vector2 get_camera_coords(const Vector2 &in_viewport_coords) const;
	Vector2 get_camera_rect_size() const;

	void _push_text_input(const String &in_text, bool in_emit_text_changed_signal = false);
	void push_text_input(const String &in_text);
	void push_input(RequiredParam<InputEvent> in_event, bool in_local_coords_arg = false);
	void notify_mouse_entered();
	void notify_mouse_exited();

	void set_disable_input(bool in_disable);
	bool is_input_disabled() const;

	void set_disable_input_override(bool in_disable);

	Vector2 get_mouse_position() const;
	void warp_mouse(const Vector2 &in_position);
	Point2 wrap_mouse_in_rect(const Vector2 &in_relative, const Rect2 &in_rect_arg);
	virtual void update_mouse_cursor_state();

#if !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)
	void set_physics_object_picking(bool in_enable);
	bool get_physics_object_picking();
	void set_physics_object_picking_sort(bool in_enable);
	bool get_physics_object_picking_sort();
	void set_physics_object_picking_first_only(bool in_enable);
	bool get_physics_object_picking_first_only();
#endif // !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)

	Variant gui_get_drag_data() const;
	String gui_get_drag_description() const;
	void gui_set_drag_description(const String &in_description);

	void gui_reset_canvas_sort_index();
	int gui_get_canvas_sort_index();

	void gui_release_focus();
	Control *gui_get_focus_owner() const;
	Control *gui_get_hovered_control() const;
	Window *get_focused_subwindow() const { return gui.subwindow_focused; }

	PackedStringArray get_configuration_warnings() const override;

	void set_debug_draw(DebugDraw in_debug_draw);
	DebugDraw get_debug_draw() const;

	int get_render_info(RenderInfoType in_type_arg, RenderInfo in_info);

	void set_snap_controls_to_pixels(bool in_enable);
	bool is_snap_controls_to_pixels_enabled() const;

	void set_snap_2d_transforms_to_pixel(bool in_enable);
	bool is_snap_2d_transforms_to_pixel_enabled() const;

	void set_snap_2d_vertices_to_pixel(bool in_enable);
	bool is_snap_2d_vertices_to_pixel_enabled() const;

	void set_input_as_handled();
	bool is_input_handled() const;

	void set_handle_input_locally(bool in_enable);
	bool is_handling_input_locally() const;

	void set_propagate_shortcuts_to_parent(bool in_enable);
	bool gui_shortcut_use_focus_owner() const;

	bool gui_is_dragging() const;
	bool gui_is_drag_successful() const;
	void gui_cancel_drag();
	void gui_perform_drop_at(const Point2 &in_pos_arg, Control *in_control = nullptr);

	Control *gui_find_control(const Point2 &in_global);

	void play_theme_sound(const Ref<AudioStream> &in_stream);

	void set_sdf_oversize(SDFOversize in_sdf_oversize);
	SDFOversize get_sdf_oversize() const;

	void set_sdf_scale(SDFScale in_sdf_scale);
	SDFScale get_sdf_scale() const;

	void set_default_canvas_item_texture_filter(DefaultCanvasItemTextureFilter in_filter);
	DefaultCanvasItemTextureFilter get_default_canvas_item_texture_filter() const;

	void _update_texture_filter_changed(bool in_propagate);
	RenderingSystemEnums::CanvasItemTextureFilter get_texture_filter_in_tree() const;

	void set_default_canvas_item_texture_repeat(DefaultCanvasItemTextureRepeat in_repeat);
	DefaultCanvasItemTextureRepeat get_default_canvas_item_texture_repeat() const;

	void _update_texture_repeat_changed(bool in_propagate);
	RenderingSystemEnums::CanvasItemTextureRepeat get_texture_repeat_in_tree() const;

	// VRS

	void set_vrs_mode(VRSMode in_vrs_mode);
	VRSMode get_vrs_mode() const;

	void set_vrs_update_mode(VRSUpdateMode in_vrs_update_mode);
	VRSUpdateMode get_vrs_update_mode() const;

	void set_vrs_texture(Ref<Texture2D> in_texture);
	Ref<Texture2D> get_vrs_texture() const;

	virtual DisplaySystemEnums::WindowID get_window_id() const = 0;

	void set_embedding_subwindows(bool in_embed);
	bool is_embedding_subwindows() const;
	TypedArray<Window> get_embedded_subwindows() const;
	void subwindow_set_popup_safe_rect(Window *in_window_arg, const Rect2i &in_rect_arg);
	Rect2i subwindow_get_popup_safe_rect(Window *in_window_arg) const;

	void set_drag_threshold(int in_threshold);
	int get_drag_threshold() const;

	Viewport *get_parent_viewport() const;
	Window *get_base_window();

	void set_canvas_cull_mask(uint32_t in_layers);
	uint32_t get_canvas_cull_mask() const;

	void set_canvas_cull_mask_bit(uint32_t in_layer, bool in_enable);
	bool get_canvas_cull_mask_bit(uint32_t in_layer) const;

#ifdef DEBUG_ENABLED
	bool is_visible_subviewport() const;
#endif // DEBUG_ENABLED

	virtual bool is_size_2d_override_stretch_enabled() const { return true; }

	Transform2D get_screen_transform() const;
	virtual Transform2D get_screen_transform_internal(bool in_absolute_position = false) const;
	virtual Transform2D get_popup_base_transform_native() const { return Transform2D(); }
	virtual Transform2D get_popup_base_transform() const { return Transform2D(); }
	virtual Viewport *get_section_root_viewport() const { return nullptr; }
	virtual bool is_attached_in_viewport() const { return false; }
	virtual bool is_sub_viewport() const { return false; }

private:
#if DEBUG_ENABLED
	template <class T>
	class CameraOverride {
	private:
		bool enabled = false;
		ObjectID overridden_camera_id;

	public:
		bool is_enabled() const;
		void enable(Viewport *in_viewport, const T *in_current_camera);
		void disable(T *in_current_camera);

		void set_overridden_camera(const T *in_camera);
		T *get_overridden_camera() const;
	};
#endif // DEBUG_ENABLED

#ifndef PLANAR_DISABLED
	// 2D audio, camera, and physics. (don't put World2D here because World2D is needed for Control nodes).
	friend class AudioListener2D; // Needs _audio_listener_2d_set and _audio_listener_2d_remove
	AudioListener2D *audio_listener_2d = nullptr;
	void _audio_listener_2d_set(AudioListener2D *in_audio_listener);
	void _audio_listener_2d_remove(AudioListener2D *in_audio_listener);
	bool is_audio_listener_2d_enabled = false;
	RID internal_audio_listener_2d;

	friend class Camera2D; // Needs _camera_2d_set
	Camera2D *camera_2d = nullptr;
	void _camera_2d_set(Camera2D *in_camera_2d);
#if DEBUG_ENABLED
	CameraOverride<Camera2D> camera_2d_override;

public:
	void enable_camera_2d_override(bool in_enable);
	bool is_camera_2d_override_enabled() const;
	Camera2D *get_overridden_camera_2d() const;
	Camera2D *get_override_camera_2d() const;
#endif // DEBUG_ENABLED

private:
#ifndef PHYSICS_PLANAR_DISABLED
	// Collider to frame
	HashMap<ObjectID, uint64_t> physics_2d_mouseover;
	// Collider & shape to frame
	HashMap<Pair<ObjectID, int>, uint64_t> physics_2d_shape_mouseover;
	// Cleans up colliders corresponding to old frames or all of them.
	void _cleanup_mouseover_colliders(bool in_clean_all_frames, bool in_paused_only, uint64_t in_frame_reference = 0);
#endif // PHYSICS_PLANAR_DISABLED
#endif // PLANAR_DISABLED

public:
	AudioListener2D *get_audio_listener_2d() const;
	void set_as_audio_listener_2d(bool in_enable);
	bool is_audio_listener_2d() const;

	Camera2D *get_camera_2d() const;
	void assign_next_enabled_camera_2d(const StringName &in_camera_group);

#ifndef SPATIAL_DISABLED
private:
	// 3D audio, camera, physics, and world.
#ifndef XR_DISABLED
	bool use_xr = false;
#endif // XR_DISABLED
	friend class AudioListener3D;
	AudioListener3D *audio_listener_3d = nullptr;
	HashSet<AudioListener3D *> audio_listener_3d_set;
	bool is_audio_listener_3d_enabled = false;
	RID internal_audio_listener_3d;
	void _update_audio_listener_3d();
	void _listener_transform_3d_changed_notify();
	void _audio_listener_3d_set(AudioListener3D *in_listener);
	bool _audio_listener_3d_add(AudioListener3D *in_listener); //true if first
	void _audio_listener_3d_remove(AudioListener3D *in_listener);
	void _audio_listener_3d_make_next_current(AudioListener3D *in_exclude);

#ifndef PHYSICS_SPATIAL_DISABLED
	void _collision_object_3d_input_event(CollisionObject3D *in_object, Camera3D *in_camera, const Ref<InputEvent> &in_input_event, const Vector3 &in_pos_arg, const Vector3 &in_normal, int in_shape);
#endif // PHYSICS_SPATIAL_DISABLED

	friend class Camera3D;
	Camera3D *camera_3d = nullptr;
#if DEBUG_ENABLED
	CameraOverride<Camera3D> camera_3d_override;
#endif // DEBUG_ENABLED
	HashSet<Camera3D *> camera_3d_set;
	void _camera_3d_transform_changed_notify();
	void _camera_3d_set(Camera3D *in_camera);
	bool _camera_3d_add(Camera3D *in_camera); //true if first
	void _camera_3d_remove(Camera3D *in_camera);
	void _camera_3d_make_next_current(Camera3D *in_exclude);

	Ref<World3D> world_3d;
	Ref<World3D> own_world_3d;
	void _own_world_3d_changed();
	void _propagate_world_3d(Entity *in_node_arg, int in_what);
	void _leave_world_3d();
	void _enter_world_3d();
	void _make_own_world_3d();

public:
	AudioListener3D *get_audio_listener_3d() const;
	void set_as_audio_listener_3d(bool in_enable);
	bool is_audio_listener_3d() const;

	Camera3D *get_camera_3d() const;

#if DEBUG_ENABLED
	void enable_camera_3d_override(bool in_enable);
	bool is_camera_3d_override_enabled() const;
	Camera3D *get_overridden_camera_3d() const;
	Camera3D *get_override_camera_3d() const;
#endif // DEBUG_ENABLED

	void set_disable_spatial(bool in_disable);
	bool is_spatial_disabled() const;

	void set_world_3d(const Ref<World3D> &in_world_3d);
	Ref<World3D> get_world_3d() const;
	Ref<World3D> find_world_3d() const;
	void set_use_own_world_3d(bool in_use_own_world_3d);
	bool is_using_own_world_3d() const;

#ifndef XR_DISABLED
	void set_use_xr(bool in_use_xr);
	bool is_using_xr() const;

#endif // XR_DISABLED
#endif // SPATIAL_DISABLED

	Viewport();
	~Viewport();
};

class SubViewport : public Viewport {
	ORBLIT_CLASS(SubViewport, Viewport);

public:
	enum ClearMode {
		CLEAR_MODE_ALWAYS,
		CLEAR_MODE_NEVER,
		CLEAR_MODE_ONCE
	};

	enum UpdateMode {
		UPDATE_DISABLED,
		UPDATE_ONCE, //then goes to disabled
		UPDATE_WHEN_VISIBLE, // default
		UPDATE_WHEN_PARENT_VISIBLE,
		UPDATE_ALWAYS
	};

private:
	UpdateMode update_mode = UPDATE_WHEN_VISIBLE;
	ClearMode clear_mode = CLEAR_MODE_ALWAYS;
	bool size_2d_override_stretch = false;

	void _internal_set_size(const Size2i &in_size_arg, const int in_view_count = 1, bool in_force = false);

protected:
	static void register_members();
	virtual DisplaySystemEnums::WindowID get_window_id() const override;
	void _notification(int in_what);

public:
	void set_size(const Size2i &in_size_arg);
	Size2i get_size() const;
	void set_size_force(const Size2i &in_size_arg);

	void set_view_count(const int in_view_count);
	int get_view_count() const;

	void set_size_2d_override(const Size2i &in_size_arg);
	Size2i get_size_2d_override() const;

	void set_size_2d_override_stretch(bool in_enable);
	bool is_size_2d_override_stretch_enabled() const override;

	void set_update_mode(UpdateMode in_mode);
	UpdateMode get_update_mode() const;

	void set_clear_mode(ClearMode in_mode);
	ClearMode get_clear_mode() const;

	virtual Transform2D get_screen_transform_internal(bool in_absolute_position = false) const override;
	virtual Transform2D get_popup_base_transform() const override;
	virtual Viewport *get_section_root_viewport() const override;
	virtual bool is_attached_in_viewport() const override;
	virtual bool is_sub_viewport() const override { return true; }

	void _validate_property(PropertyInfo &in_property) const;
	SubViewport();
};
DECLARE_VARIANT_ENUM(Viewport::Scaling3DMode);
DECLARE_VARIANT_ENUM(SubViewport::UpdateMode);
DECLARE_VARIANT_ENUM(Viewport::PositionalShadowAtlasQuadrantSubdiv);
DECLARE_VARIANT_ENUM(Viewport::MSAA);
DECLARE_VARIANT_ENUM(Viewport::AnisotropicFiltering);
DECLARE_VARIANT_ENUM(Viewport::ScreenSpaceAA);
DECLARE_VARIANT_ENUM(Viewport::DebugDraw);
DECLARE_VARIANT_ENUM(Viewport::SDFScale);
DECLARE_VARIANT_ENUM(Viewport::SDFOversize);
DECLARE_VARIANT_ENUM(Viewport::VRSMode);
DECLARE_VARIANT_ENUM(Viewport::VRSUpdateMode);
DECLARE_VARIANT_ENUM(SubViewport::ClearMode);
DECLARE_VARIANT_ENUM(Viewport::RenderInfo);
DECLARE_VARIANT_ENUM(Viewport::RenderInfoType);
DECLARE_VARIANT_ENUM(Viewport::DefaultCanvasItemTextureFilter);
DECLARE_VARIANT_ENUM(Viewport::DefaultCanvasItemTextureRepeat);
