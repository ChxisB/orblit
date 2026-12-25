/**************************************************************************/
/*  viewport.cpp                                                          */

#include "viewport.h"

STATIC_ASSERT_INCOMPLETE_TYPE(class, RenderingSystem);

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/containers/pair.h"
#include "core/containers/sort_array.h"
#include "core/debugger/engine_debugger.h"
#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/audio/audio_stream_player.h"
#include "scene/resources/dpi_texture.h"
#include "scene/resources/mesh.h"
#include "scene/resources/style_box_flat.h"
#include "scene/resources/text_line.h"
#include "scene/resources/world_planar.h"
#include "scene/stage/canvas_layer.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/control.h"
#include "scene/ui/label.h"
#include "scene/ui/popup.h"
#include "scene/ui/subviewport_container.h"
#include "scene/ui/tooltip_arrow.h"
#include "systems/audio/audio_system.h"
#include "systems/display/display_system.h"
#include "systems/rendering/rendering_system.h"
#include "systems/rendering/rendering_system_enums.h"
#include "systems/rendering/rendering_system_globals.h"

#ifndef PLANAR_DISABLED
#include "scene/planar/audio_listener_planar.h"
#include "scene/planar/camera_planar.h"
#endif // PLANAR_DISABLED

#ifndef SPATIAL_DISABLED
#include "scene/resources/spatial/world_spatial.h"
#include "scene/spatial/audio_listener_spatial.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/world_environment.h"
#endif // SPATIAL_DISABLED

#ifndef PHYSICS_PLANAR_DISABLED
#include "scene/planar/physics/collision_object_planar.h"
#include "systems/physics_planar/direct_states/physics_direct_space_state_planar.h"
#include "systems/physics_planar/physics_system_planar.h"
#endif // PHYSICS_PLANAR_DISABLED

#ifndef PHYSICS_SPATIAL_DISABLED
#include "scene/spatial/physics/collision_object_spatial.h"
#include "systems/physics_spatial/physics_system_spatial.h"
#endif // PHYSICS_SPATIAL_DISABLED

#ifndef XR_DISABLED
#include "systems/rendering/rendering_system_globals.h"
#include "systems/xr/xr_interface.h"
#include "systems/xr/xr_system.h"
#endif // XR_DISABLED

void ViewportTexture::_leave_viewport() {
	if (vp) {
		vp->viewport_textures.erase(this);
		vp = nullptr;
	}
}

// Finds the viewport in the scene this texture is local to, once per change.
void ViewportTexture::setup_local_to_scene() {
	Entity *scene = get_local_scene();
	if (!vp_changed || vp_pending || !scene) {
		return;
	}
	_leave_viewport();

	// The path only resolves once the whole scene has started.
	if (scene->is_ready()) {
		_setup_local_to_scene(scene);
		return;
	}
	scene->connect(SCENE_NAME(started), member_callable(this, &ViewportTexture::_setup_local_to_scene).bind(scene), CONNECT_ONE_SHOT);
	vp_pending = true;
}

void ViewportTexture::reset_local_to_scene() {
	vp_changed = true;
	_leave_viewport();

	// Users of the proxy see a placeholder until the next setup.
	if (proxy.is_valid() && proxy_ph.is_null()) {
		proxy_ph = RS::get_singleton()->texture_2d_placeholder_create();
		RS::get_singleton()->texture_proxy_update(proxy, proxy_ph);
	}
}

void ViewportTexture::set_viewport_path_in_scene(const EntityPath &in_path) {
	if (path == in_path) {
		return;
	}
	path = in_path;
	reset_local_to_scene();

	if (get_local_scene() && !path.is_empty()) {
		setup_local_to_scene();
		return;
	}
	// An empty path leaves nothing to set up.
	vp_changed = vp_changed && !path.is_empty();
	emit_changed();
}

EntityPath ViewportTexture::get_viewport_path_in_scene() const {
	return path;
}

int ViewportTexture::get_width() const {
	if (!vp) {
		_err_print_viewport_not_set();
		return 0;
	}
	if (vp->is_sub_viewport()) {
		return vp->size.width;
	}
	return vp->size.width * vp->get_stretch_transform().get_scale().width;
}

int ViewportTexture::get_height() const {
	if (!vp) {
		_err_print_viewport_not_set();
		return 0;
	}
	if (vp->is_sub_viewport()) {
		return vp->size.height;
	}
	return vp->size.height * vp->get_stretch_transform().get_scale().height;
}

Size2 ViewportTexture::get_size() const {
	if (!vp) {
		_err_print_viewport_not_set();
		return Size2();
	}
	if (vp->is_sub_viewport()) {
		return vp->size;
	}
	// A window renders at its stretched size.
	return (Size2(vp->size) * vp->get_stretch_transform().get_scale()).ceil();
}

RID ViewportTexture::get_rid() const {
	if (proxy.is_null()) {
		proxy_ph = RS::get_singleton()->texture_2d_placeholder_create();
		proxy = RS::get_singleton()->texture_proxy_create(proxy_ph);
	}
	return proxy;
}

bool ViewportTexture::has_alpha() const {
	return false;
}

Ref<Image> ViewportTexture::get_image() const {
	if (!vp) {
		_err_print_viewport_not_set();
		return Ref<Image>();
	}
	return RS::get_singleton()->texture_2d_get(vp->texture_rid);
}

void ViewportTexture::_err_print_viewport_not_set() const {
	if (!vp_pending && !vp_changed) {
		PRINT_ERROR("Viewport Texture must be set to use it.");
	}
}

void ViewportTexture::_setup_local_to_scene(const Entity *in_loc_scene) {
	// A failed lookup must not leave the texture waiting.
	vp_pending = false;

	Entity *found = in_loc_scene->get_entity_or_null(path);
	RETURN_IF_NULL_MSG(found, "Path to node is invalid: '" + String(path) + "'.");
	vp = Object::cast_to<Viewport>(found);
	RETURN_IF_NULL_MSG(vp, "Path to node does not point to a viewport: '" + String(path) + "'.");
	vp->viewport_textures.insert(this);

	RETURN_IF_NULL(RenderingSystem::get_singleton());
	if (proxy_ph.is_valid()) {
		RS::get_singleton()->texture_proxy_update(proxy, vp->texture_rid);
		RS::get_singleton()->free_rid(proxy_ph);
		proxy_ph = RID();
	} else {
		// Without a placeholder there is no proxy yet either.
		RETURN_IF(proxy.is_valid());
		proxy = RS::get_singleton()->texture_proxy_create(vp->texture_rid);
	}
	vp_changed = false;
	emit_changed();
}

void ViewportTexture::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_viewport_path_in_scene", "path"), &ViewportTexture::set_viewport_path_in_scene);
	ClassRegistry::bind_method(D_METHOD("get_viewport_path_in_scene"), &ViewportTexture::get_viewport_path_in_scene);

	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "viewport_path", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "Viewport", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_ENTITY_PATH_FROM_SCENE_ROOT), "set_viewport_path_in_scene", "get_viewport_path_in_scene");
}

ViewportTexture::ViewportTexture() {
	set_local_to_scene(true);
}

ViewportTexture::~ViewportTexture() {
	_leave_viewport();

	RETURN_IF_NULL(RenderingSystem::get_singleton());
	if (proxy_ph.is_valid()) {
		RS::get_singleton()->free_rid(proxy_ph);
	}
	if (proxy.is_valid()) {
		RS::get_singleton()->free_rid(proxy);
	}
}

static void update_draw_order(Entity *in_node) {
	CanvasItem *item = Object::cast_to<CanvasItem>(in_node);
	if (item) {
		item->update_draw_order();
		return;
	}
	CanvasLayer *layer = Object::cast_to<CanvasLayer>(in_node);
	if (layer) {
		layer->update_draw_order();
	}
}

// Runs once a frame for parents whose children were reordered.
void Viewport::_process_dirty_canvas_parent_orders() {
	for (const ObjectID &id : gui.canvas_parents_with_dirty_order) {
		Entity *owner = static_cast<Entity *>(ObjectRegistry::get_instance(id));
		// It can be deleted after it was marked.
		if (!owner) {
			continue;
		}
		for (int i = 0; i < owner->get_child_count(); i++) {
			update_draw_order(owner->get_child(i));
		}
	}
	gui.canvas_parents_with_dirty_order.clear();
}

// A window stays on top through its own flag, or as the blocking child of one
// that does.
static bool stays_on_top(const Window *in_window) {
	const Window *owner = in_window->get_parent_visible_window();
	const bool owner_on_top = owner != nullptr && owner->get_flag(Window::FLAG_ALWAYS_ON_TOP);
	return in_window->get_flag(Window::FLAG_ALWAYS_ON_TOP) || (owner_on_top && in_window->is_exclusive());
}

void Viewport::_sub_window_raise_on_top_windows() {
	// Walks from the front so that windows already raised keep their order.
	int slot = gui.sub_windows.size() - 1;
	for (int index = slot; index >= 0; index--) {
		const SubWindow sub = gui.sub_windows[index];
		if (!stays_on_top(sub.window)) {
			continue;
		}
		if (index != slot) {
			gui.sub_windows.remove_at(index);
			gui.sub_windows.insert(slot, sub);
		}
		slot--;
	}
}

// A window that blocks its parent has to be drawn in front of it.
void Viewport::_sub_window_raise_exclusive_children() {
	for (int owner = 0; owner < gui.sub_windows.size(); owner++) {
		Window *blocker = gui.sub_windows[owner].window->get_exclusive_child();
		if (blocker == nullptr || !blocker->is_visible()) {
			continue;
		}
		const int index = _sub_window_find(blocker);
		if (index >= 0 && index < owner) {
			const SubWindow sub = gui.sub_windows[index];
			gui.sub_windows.remove_at(index);
			gui.sub_windows.insert(owner, sub);
		}
	}
}

void Viewport::_sub_window_update_order() {
	if (gui.sub_windows.size() < 2) {
		return;
	}

	_sub_window_raise_on_top_windows();
	_sub_window_raise_exclusive_children();

	for (int i = 0; i < gui.sub_windows.size(); i++) {
		RS::get_singleton()->canvas_item_set_draw_index(gui.sub_windows[i].canvas_item, i);
	}
}

void Viewport::_sub_window_raise(Window *in_window_arg) {
	const int index = _sub_window_find(in_window_arg);
	RETURN_IF(index == -1);

	const SubWindow sub = gui.sub_windows[index];
	gui.sub_windows.remove_at(index);
	gui.sub_windows.push_back(sub);
	_sub_window_update_order();
}

// Embedded windows draw on a canvas of their own, above everything else.
void Viewport::_sub_window_create_canvas() {
	subwindow_canvas = RS::get_singleton()->canvas_create();
	RS::get_singleton()->viewport_attach_canvas(viewport, subwindow_canvas);
	RS::get_singleton()->viewport_set_canvas_stacking(viewport, subwindow_canvas, SUBWINDOW_CANVAS_LAYER, 0);
}

void Viewport::_sub_window_register(Window *in_window_arg) {
	RETURN_IF(!is_inside_stage());
	RETURN_IF(_sub_window_find(in_window_arg) != -1);

	if (gui.sub_windows.is_empty()) {
		_sub_window_create_canvas();
	}
	SubWindow sub;
	sub.canvas_item = RS::get_singleton()->canvas_item_create();
	RS::get_singleton()->canvas_item_set_parent(sub.canvas_item, subwindow_canvas);
	sub.window = in_window_arg;
	gui.sub_windows.push_back(sub);

	if (gui.subwindow_drag != SUB_WINDOW_DRAG_DISABLED) {
		// The window in the middle of a drag stays in front.
		_sub_window_raise(gui.currently_dragged_subwindow);
	} else if (in_window_arg->get_flag(Window::FLAG_NO_FOCUS)) {
		_sub_window_update_order();
	} else {
		_sub_window_grab_focus(in_window_arg);
	}

	RenderingSystem::get_singleton()->viewport_set_parent_viewport(in_window_arg->viewport, viewport);
}

void Viewport::_sub_window_draw_title(Window *in_window_arg, const RID &in_item, const Rect2i &in_rect_arg, real_t in_space) {
	const auto &theme = in_window_arg->theme_cache;
	TextLine title = TextLine(in_window_arg->get_displayed_title(), theme.title_font, theme.title_font_size);
	title.set_width(in_space);
	title.set_direction(in_window_arg->is_layout_rtl() ? TextSystem::DIRECTION_RTL : TextSystem::DIRECTION_LTR);

	// Centered in the title bar, which sits above the window.
	const int x = (in_rect_arg.size.width - title.get_size().x) / 2;
	const int y = (-theme.title_height - title.get_size().y) / 2;
	const Point2 position = in_rect_arg.position + Point2(x, y);

	if (theme.title_outline_size > 0 && theme.title_outline_modulate.a > 0) {
		title.draw_outline(in_item, position, theme.title_outline_size, theme.title_outline_modulate);
	}
	title.draw(in_item, position, theme.title_color);
}

// The border, the title and the close button of a window that has them.
void Viewport::_sub_window_draw_frame(Window *in_window_arg, const RID &in_item, const Rect2i &in_rect_arg) {
	TextSystem::set_current_drawn_item_oversampling(get_oversampling());

	const auto &theme = in_window_arg->theme_cache;
	const Ref<StyleBox> border = gui.subwindow_focused == in_window_arg ? theme.embedded_border : theme.embedded_unfocused_border;
	border->draw(in_item, in_rect_arg);

	const real_t title_space = in_rect_arg.size.width - border->get_minimum_size().x - theme.close_h_offset;
	if (title_space > 0) {
		_sub_window_draw_title(in_window_arg, in_item, in_rect_arg, title_space);
	}

	const bool pressed = gui.subwindow_focused == in_window_arg && gui.subwindow_drag == SUB_WINDOW_DRAG_CLOSE && gui.subwindow_drag_close_inside;
	const Ref<Texture2D> icon = pressed ? theme.close_pressed : theme.close;
	icon->draw(in_item, in_rect_arg.position + Vector2(in_rect_arg.size.width - theme.close_h_offset, -theme.close_v_offset));

	TextSystem::set_current_drawn_item_oversampling(0.0);
}

void Viewport::_sub_window_draw_content(Window *in_window_arg, const RID &in_item, const Rect2i &in_rect_arg) {
	const Transform2D xform = in_window_arg->window_transform * in_window_arg->stretch_transform;
	Rect2 content = xform.xform(in_window_arg->get_visible_rect());
	content.position += in_window_arg->get_position();

	// Black bars fill whatever the content leaves empty.
	if (content != in_rect_arg) {
		RS::get_singleton()->canvas_item_add_rect(in_item, in_rect_arg, Color());
	}
	RS::get_singleton()->canvas_item_add_texture_rect(in_item, content, in_window_arg->get_texture()->get_rid());
}

void Viewport::_sub_window_update(Window *in_window_arg) {
	const int index = _sub_window_find(in_window_arg);
	// A deferred update can arrive after the window has closed.
	if (index == -1) {
		return;
	}

	const RID item = gui.sub_windows[index].canvas_item;

	RS::get_singleton()->canvas_item_clear(item);
	const Rect2i rect = Rect2i(in_window_arg->get_position(), in_window_arg->get_size());
	if (!in_window_arg->get_flag(Window::FLAG_BORDERLESS)) {
		_sub_window_draw_frame(in_window_arg, item, rect);
	}
	_sub_window_draw_content(in_window_arg, item, rect);
}

void Viewport::_sub_window_release_focus() {
	if (!gui.subwindow_focused) {
		return;
	}
	gui.subwindow_focused->_event_callback(DisplaySystemEnums::WINDOW_EVENT_FOCUS_OUT);
	gui.subwindow_focused = nullptr;
	gui.subwindow_drag = SUB_WINDOW_DRAG_DISABLED;
}

// Tells whoever holds the focus that it is about to move.
void Viewport::_sub_window_announce_focus_loss() {
	if (gui.subwindow_focused) {
		gui.subwindow_focused->_event_callback(DisplaySystemEnums::WINDOW_EVENT_FOCUS_OUT);
		gui.subwindow_drag = SUB_WINDOW_DRAG_DISABLED;
		return;
	}

	Window *own = Object::cast_to<Window>(this);
	if (own) {
		own->_event_callback(DisplaySystemEnums::WINDOW_EVENT_FOCUS_OUT);
	}
}

// A null window hands the focus back to this viewport's own window.
void Viewport::_sub_window_grab_focus(Window *in_window_arg) {
	if (in_window_arg == nullptr) {
		_sub_window_release_focus();
		Window *own = Object::cast_to<Window>(this);
		if (own) {
			own->_event_callback(DisplaySystemEnums::WINDOW_EVENT_FOCUS_IN);
		}
		return;
	}

	RETURN_IF(_sub_window_find(in_window_arg) == -1);

	if (in_window_arg->get_flag(Window::FLAG_NO_FOCUS)) {
		// It can only come to the front.
		_sub_window_release_focus();
		_sub_window_raise(in_window_arg);
		return;
	}

	if (gui.subwindow_focused == in_window_arg) {
		return;
	}
	_sub_window_announce_focus_loss();

	Window *previous = gui.subwindow_focused;
	gui.subwindow_focused = in_window_arg;
	gui.subwindow_focused->_event_callback(DisplaySystemEnums::WINDOW_EVENT_FOCUS_IN);
	_sub_window_raise(in_window_arg);

	// Both borders change with the focus.
	if (previous) {
		_sub_window_update(previous);
	}
	_sub_window_update(in_window_arg);
}

// The focus of a closing window goes to its parent, or else to this window.
void Viewport::_sub_window_pass_focus_on(Window *in_window_arg) {
	Window *owner = in_window_arg->get_parent_visible_window();

	gui.subwindow_focused->_event_callback(DisplaySystemEnums::WINDOW_EVENT_FOCUS_OUT);

	Window *heir = owner ? owner : Object::cast_to<Window>(this);
	// This viewport's own window is not an embedded one, so none is focused.
	gui.subwindow_focused = heir && _sub_window_find(heir) != -1 ? heir : nullptr;
	if (heir) {
		heir->_event_callback(DisplaySystemEnums::WINDOW_EVENT_FOCUS_IN);
	}
}

void Viewport::_sub_window_remove(Window *in_window_arg) {
	const int index = _sub_window_find(in_window_arg);
	RETURN_IF(index == -1);
	RETURN_IF_NULL(RenderingSystem::get_singleton());

	const SubWindow sub = gui.sub_windows[index];
	if (gui.subwindow_over == sub.window) {
		_leave_subwindow_over();
	}
	RS::get_singleton()->free_rid(sub.canvas_item);
	gui.sub_windows.remove_at(index);

	if (gui.sub_windows.is_empty()) {
		RS::get_singleton()->free_rid(subwindow_canvas);
		subwindow_canvas = RID();
	}

	if (gui.currently_dragged_subwindow == in_window_arg) {
		gui.subwindow_drag = SUB_WINDOW_DRAG_DISABLED;
		gui.currently_dragged_subwindow = nullptr;
	}
	if (gui.subwindow_focused == in_window_arg) {
		_sub_window_pass_focus_on(in_window_arg);
	}

	RenderingSystem::get_singleton()->viewport_set_parent_viewport(in_window_arg->viewport, in_window_arg->parent ? in_window_arg->parent->viewport : RID());
}

int Viewport::_sub_window_find(Window *in_window_arg) const {
	for (int i = 0; i < gui.sub_windows.size(); i++) {
		if (gui.sub_windows[i].window == in_window_arg) {
			return i;
		}
	}

	return -1;
}

void Viewport::_update_viewport_path() {
	if (!is_inside_stage()) {
		return;
	}

	for (ViewportTexture *E : viewport_textures) {
		Entity *loc_scene = E->get_local_scene();
		if (loc_scene && loc_scene->is_inside_stage()) {
			E->path = loc_scene->get_path_to(this);
		}
	}
}

bool Viewport::_can_hide_focus_state() {
	return Engine::get_singleton()->is_editor_hint() || GET_PROJECT_SETTING_CACHED(int, "gui/common/show_focus_state_on_pointer_event") < 2;
}

// A focus ring hidden by a click comes back if the project stops hiding it.
void Viewport::_on_settings_changed() {
	if (gui.hide_focus && !_can_hide_focus_state()) {
		gui.hide_focus = false;
		if (gui.key_focus) {
			gui.key_focus->queue_redraw();
		}
	}
}

// The first in tree order, for when a scene names no current one.
template <typename T>
static void make_first_current(const HashSet<T *> &in_candidates) {
	T *first = nullptr;
	for (T *candidate : in_candidates) {
		if (first == nullptr || first->is_greater_than(candidate)) {
			first = candidate;
		}
	}
	if (first) {
		first->make_current();
	}
}

void Viewport::_create_contact_debug_2d() {
#ifndef PHYSICS_PLANAR_DISABLED
	if (!PhysicsSystem2D::get_singleton()->debug_is_enabled()) {
		return;
	}
	PhysicsSystem2D::get_singleton()->space_set_debug_contacts(find_world_2d()->get_space(), get_stage()->get_collision_debug_contact_count());
	contact_2d_debug = RenderingSystem::get_singleton()->canvas_item_create();
	RenderingSystem::get_singleton()->canvas_item_set_parent(contact_2d_debug, current_canvas);
	set_internal_step_enabled(true);
#endif // PHYSICS_PLANAR_DISABLED
}

void Viewport::_create_contact_debug_3d() {
#ifndef PHYSICS_SPATIAL_DISABLED
	if (!PhysicsSystem3D::get_singleton()->debug_is_enabled()) {
		return;
	}
	const int capacity = get_stage()->get_collision_debug_contact_count();
	PhysicsSystem3D::get_singleton()->space_set_debug_contacts(find_world_3d()->get_space(), capacity);

	RenderingSystem *server = RenderingSystem::get_singleton();
	contact_3d_debug_multimesh = server->multimesh_create();
	server->multimesh_allocate_data(contact_3d_debug_multimesh, capacity, RenderingSystemEnums::MULTIMESH_TRANSFORM_3D, false);
	server->multimesh_set_visible_instances(contact_3d_debug_multimesh, 0);
	server->multimesh_set_mesh(contact_3d_debug_multimesh, get_stage()->get_debug_contact_mesh()->get_rid());
	contact_3d_debug_instance = server->instance_create();
	server->instance_set_base(contact_3d_debug_instance, contact_3d_debug_multimesh);
	server->instance_set_scenario(contact_3d_debug_instance, find_world_3d()->get_scenario());
	server->instance_geometry_set_flag(contact_3d_debug_instance, RenderingSystemEnums::INSTANCE_FLAG_DRAW_NEXT_FRAME_IF_VISIBLE, true);
	set_internal_step_enabled(true);
#endif // PHYSICS_SPATIAL_DISABLED
}

void Viewport::_free_contact_debug() {
#ifndef PHYSICS_PLANAR_DISABLED
	if (contact_2d_debug.is_valid()) {
		RenderingSystem::get_singleton()->free_rid(contact_2d_debug);
		contact_2d_debug = RID();
	}
#endif // PHYSICS_PLANAR_DISABLED
#ifndef PHYSICS_SPATIAL_DISABLED
	if (contact_3d_debug_multimesh.is_valid()) {
		RenderingSystem::get_singleton()->free_rid(contact_3d_debug_multimesh);
		RenderingSystem::get_singleton()->free_rid(contact_3d_debug_instance);
		contact_3d_debug_instance = RID();
		contact_3d_debug_multimesh = RID();
	}
#endif // PHYSICS_SPATIAL_DISABLED
}

void Viewport::_draw_contact_debug_2d() {
#ifndef PHYSICS_PLANAR_DISABLED
	if (!PhysicsSystem2D::get_singleton()->debug_is_enabled() || !contact_2d_debug.is_valid()) {
		return;
	}
	RenderingSystem::get_singleton()->canvas_item_clear(contact_2d_debug);
	// Above everything drawn by the scene.
	RenderingSystem::get_singleton()->canvas_item_set_draw_index(contact_2d_debug, 0xFFFFF);

	const Vector<Vector2> points = PhysicsSystem2D::get_singleton()->space_get_contacts(find_world_2d()->get_space());
	const int count = PhysicsSystem2D::get_singleton()->space_get_contact_count(find_world_2d()->get_space());
	const Color color = get_stage()->get_debug_collision_contact_color();
	for (int i = 0; i < count; i++) {
		RenderingSystem::get_singleton()->canvas_item_add_rect(contact_2d_debug, Rect2(points[i] - Vector2(2, 2), Vector2(5, 5)), color);
	}
#endif // PHYSICS_PLANAR_DISABLED
}

void Viewport::_draw_contact_debug_3d() {
#ifndef PHYSICS_SPATIAL_DISABLED
	if (!PhysicsSystem3D::get_singleton()->debug_is_enabled() || !contact_3d_debug_multimesh.is_valid()) {
		return;
	}
	const Vector<Vector3> points = PhysicsSystem3D::get_singleton()->space_get_contacts(find_world_3d()->get_space());
	const int count = PhysicsSystem3D::get_singleton()->space_get_contact_count(find_world_3d()->get_space());

	RS::get_singleton()->multimesh_set_visible_instances(contact_3d_debug_multimesh, count);
	for (int i = 0; i < count; i++) {
		Transform3D placement;
		placement.origin = points[i];
		RS::get_singleton()->multimesh_instance_set_transform(contact_3d_debug_multimesh, i, placement);
	}
#endif // PHYSICS_SPATIAL_DISABLED
}

void Viewport::_enter_viewport_stage() {
	_update_viewport_path();

	RenderingSystem *server = RenderingSystem::get_singleton();
	if (get_parent()) {
		parent = get_parent()->get_viewport();
		server->viewport_set_parent_viewport(viewport, parent->get_viewport_rid());
	} else {
		parent = nullptr;
	}

	current_canvas = find_world_2d()->get_canvas();
	server->viewport_attach_canvas(viewport, current_canvas);
	server->viewport_set_canvas_transform(viewport, current_canvas, canvas_transform);
	server->viewport_set_canvas_cull_mask(viewport, canvas_cull_mask);
	_update_audio_listener_2d();
#ifndef SPATIAL_DISABLED
	server->viewport_set_scenario(viewport, find_world_3d()->get_scenario());
	_update_audio_listener_3d();
#endif // SPATIAL_DISABLED

	add_to_group("_viewports");
	_create_contact_debug_2d();
	_create_contact_debug_3d();
	_update_texture_filter_changed(false);
	_update_texture_repeat_changed(false);
}

void Viewport::_exit_viewport_stage() {
	_gui_cancel_tooltip();

	RenderingSystem::get_singleton()->viewport_set_scenario(viewport, RID());
	RenderingSystem::get_singleton()->viewport_remove_canvas(viewport, current_canvas);
	_free_contact_debug();

	remove_from_group("_viewports");
	set_internal_step_enabled(false);

	RS::get_singleton()->viewport_set_active(viewport, false);
	RenderingSystem::get_singleton()->viewport_set_parent_viewport(viewport, RID());
}

void Viewport::_make_first_3d_current() {
#ifndef SPATIAL_DISABLED
	if (audio_listener_3d_set.size() && !audio_listener_3d) {
		make_first_current(audio_listener_3d_set);
	}
	if (camera_3d_set.size() && !camera_3d) {
		make_first_current(camera_3d_set);
	}
#endif // SPATIAL_DISABLED
}

// Long but flat, with one case for each notification.
void Viewport::_notification(int in_what) {
	ERR_MAIN_THREAD_GUARD;

	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_enter_viewport_stage();
		} break;

		case NOTIFICATION_START: {
			_make_first_3d_current();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			_exit_viewport_stage();
		} break;

		case NOTIFICATION_PATH_RENAMED: {
			_update_viewport_path();
		} break;

#ifndef XR_DISABLED
		case NOTIFICATION_INTERNAL_FRAME: {
			// XR decides the size and has no signal for it, so it is polled.
			if (use_xr) {
				_check_xr_size();
			}
		} break;
#endif // XR_DISABLED

#if !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)
		case NOTIFICATION_INTERNAL_STEP: {
			if (get_stage()) {
				_draw_contact_debug_2d();
				_draw_contact_debug_3d();
			}
		} break;
#endif // !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)

		case NOTIFICATION_VP_MOUSE_ENTER: {
			gui.mouse_in_viewport = true;
		} break;

		case NOTIFICATION_VP_MOUSE_EXIT: {
			// A held button keeps its control, so a scrollbar can be dragged
			// past the edge.
			gui.mouse_in_viewport = false;
			_drop_physics_mouseover();
		} break;

		case NOTIFICATION_WM_WINDOW_FOCUS_OUT: {
			// The held button ends here. Hover stays until the operating system
			// reports that the mouse left.
			_gui_cancel_tooltip();
			_drop_physics_mouseover();
			_drop_mouse_focus();
		} break;

		case NOTIFICATION_PREDELETE: {
			if (gui_parent) {
				gui_parent->gui.tooltip_popup = nullptr;
				gui_parent->gui.tooltip_label = nullptr;
			}
		} break;
	}
}
// The viewport that keeps the handled flag for a whole chain of sub viewports.
static Viewport *find_window_viewport(Viewport *in_viewport) {
	while (!Object::cast_to<Window>(in_viewport) && in_viewport->get_parent()) {
		in_viewport = in_viewport->get_parent()->get_viewport();
	}
	return in_viewport;
}

void Viewport::_reset_input_handled() {
	local_input_handled = false;
	if (!handle_input_locally) {
		find_window_viewport(this)->local_input_handled = false;
	}
}

static bool is_left_button(const Ref<InputEvent> &in_event, bool in_pressed) {
	const Ref<InputEventMouseButton> button = in_event;
	return button.is_valid() && button->get_button_index() == MouseButton::LEFT && button->is_pressed() == in_pressed;
}

#if !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)
// One event waiting to be matched against the physics objects under it.
struct Viewport::PickEvent {
	Ref<InputEvent> event;
	Vector2 position;
	bool is_mouse = false;

	explicit PickEvent(const Ref<InputEvent> &in_event) :
			event(in_event) {
		const Ref<InputEventMouse> mouse = in_event;
		if (mouse.is_valid()) {
			position = mouse->get_position();
			is_mouse = true;
		}
		const Ref<InputEventScreenDrag> drag = in_event;
		if (drag.is_valid()) {
			position = drag->get_position();
		}
		const Ref<InputEventScreenTouch> touch = in_event;
		if (touch.is_valid()) {
			position = touch->get_position();
		}
	}

	// A motion the engine made up, because objects can move under a still mouse.
	bool is_synthetic_motion() const {
		const Ref<InputEventMouseMotion> motion = event;
		return motion.is_valid() && motion->get_device() == InputEvent::DEVICE_ID_INTERNAL;
	}
};

#ifndef PHYSICS_PLANAR_DISABLED
// Front to back: the higher z index first, then the later one in the tree.
struct CollisionObjectFrontFirst {
	bool operator()(const PS2DT::ShapeResult &in_a_arg, const PS2DT::ShapeResult &in_b_arg) const {
		if (!in_a_arg.collider_id.is_valid() || !in_b_arg.collider_id.is_valid()) {
			return false;
		}
		CollisionObject2D *a = ObjectRegistry::get_instance<CollisionObject2D>(in_a_arg.collider_id);
		CollisionObject2D *b = ObjectRegistry::get_instance<CollisionObject2D>(in_b_arg.collider_id);
		if (!a || !b) {
			return false;
		}
		const int z_a = a->get_effective_z_index();
		const int z_b = b->get_effective_z_index();
		if (z_a != z_b) {
			return z_b < z_a;
		}
		return a->is_greater_than(b);
	}
};

// Records that the mouse is over a shape and announces it the first time.
void Viewport::_mark_hover_2d(CollisionObject2D *in_object, const ObjectID &in_id, int in_shape, uint64_t in_frame) {
	HashMap<ObjectID, uint64_t>::Iterator object = physics_2d_mouseover.find(in_id);
	if (!object) {
		physics_2d_mouseover.insert(in_id, in_frame);
		in_object->_mouse_enter();
	} else {
		object->value = in_frame;
	}

	HashMap<Pair<ObjectID, int>, uint64_t>::Iterator shape = physics_2d_shape_mouseover.find(Pair(in_id, in_shape));
	if (!shape) {
		physics_2d_shape_mouseover.insert(Pair(in_id, in_shape), in_frame);
		in_object->_mouse_shape_enter(in_shape);
	} else {
		shape->value = in_frame;
	}
}

// Delivers the event to the shapes under it on one canvas layer. A null layer
// is this viewport's own canvas.
void Viewport::_pick_canvas_2d(PhysicsDirectSpaceState2D *in_space, const CanvasLayer *in_layer, const PickEvent &in_pick, uint64_t in_frame) {
	const Transform2D transform = in_layer ? in_layer->get_final_transform() : get_canvas_transform();

	PS2DT::PointParameters query;
	query.position = transform.affine_inverse().xform(in_pick.position);
	query.canvas_instance_id = in_layer ? in_layer->get_instance_id() : ObjectID();
	query.collide_with_areas = true;
	query.pick_point = true;

	PS2DT::ShapeResult hits[64];
	const int count = in_space->intersect_point(query, hits, 64);
	if (physics_object_picking_sort) {
		SortArray<PS2DT::ShapeResult, CollisionObjectFrontFirst> sorter;
		sorter.sort(hits, count);
	}

	for (int i = 0; i < count && !is_input_handled(); i++) {
		CollisionObject2D *object = ObjectRegistry::get_instance<CollisionObject2D>(hits[i].collider_id);
		if (!object || !object->can_run()) {
			continue;
		}
		// A made up motion only matters to an object the mouse is new to.
		const bool send = !(in_pick.is_synthetic_motion() && physics_2d_mouseover.has(hits[i].collider_id));
		if (in_pick.is_mouse) {
			_mark_hover_2d(object, hits[i].collider_id, hits[i].shape, in_frame);
		}
		if (send) {
			object->_input_event_call(this, in_pick.event, hits[i].shape);
		}
		if (physics_object_picking_first_only) {
			return;
		}
	}
}

void Viewport::_pick_2d(PhysicsDirectSpaceState2D *in_space, const PickEvent &in_pick) {
	const uint64_t frame = get_stage()->get_frame();
	for (const CanvasLayer *layer : canvas_layers) {
		_pick_canvas_2d(in_space, layer, in_pick, frame);
	}
	// Whatever this mouse event did not reach is no longer hovered.
	if (in_pick.is_mouse) {
		_cleanup_mouseover_colliders(false, false, frame);
	}
}
#endif // PHYSICS_PLANAR_DISABLED

#ifndef PHYSICS_SPATIAL_DISABLED
// What one frame of picking remembers, so events at one point cast one ray.
struct Viewport::Pick3D {
	Vector2 last_position = Vector2(1e20, 1e20);
	CollisionObject3D *last_object = nullptr;
	ObjectID last_id;
	PS3DT::RayResult result;
};

// A captured object keeps receiving events until the left button is released.
void Viewport::_update_pick_capture(CollisionObject3D *in_captured, const PickEvent &in_pick, Pick3D &io_state) {
	if (!physics_object_capture.is_valid()) {
		return;
	}
	if (!in_captured || !in_captured->is_inside_stage() || !camera_3d || is_left_button(in_pick.event, false)) {
		physics_object_capture = ObjectID();
		return;
	}
	io_state.last_id = physics_object_capture;
	io_state.last_object = in_captured;
}

void Viewport::_capture_on_press(const CollisionObject3D *in_object, const PickEvent &in_pick, const ObjectID &in_id) {
	if (in_object->get_capture_input_on_drag() && is_left_button(in_pick.event, true)) {
		physics_object_capture = in_id;
	}
}

void Viewport::_move_physics_object_over(CollisionObject3D *in_object, const ObjectID &in_id) {
	if (physics_object_over.is_valid()) {
		CollisionObject3D *previous = ObjectRegistry::get_instance<CollisionObject3D>(physics_object_over);
		if (previous && previous->is_inside_stage()) {
			previous->_mouse_exit();
		}
	}
	if (in_id.is_valid()) {
		ASSERT_IN_DEV_BUILD(in_object);
		in_object->_mouse_enter();
	}
	physics_object_over = in_id;
}

// The mouse has not moved, so the last hit still stands.
void Viewport::_repeat_pick_3d(const PickEvent &in_pick, Pick3D &io_state) {
	if (!io_state.last_id.is_valid()) {
		return;
	}
	CollisionObject3D *object = ObjectRegistry::get_instance<CollisionObject3D>(io_state.last_id);
	if (!object || object != io_state.last_object || !object->is_inside_stage()) {
		io_state.last_id = ObjectID();
		io_state.last_object = nullptr;
		return;
	}
	_collision_object_3d_input_event(object, camera_3d, in_pick.event, io_state.result.position, io_state.result.normal, io_state.result.shape);
	_capture_on_press(object, in_pick, io_state.last_id);
}

void Viewport::_ray_pick_3d(const PickEvent &in_pick, CollisionObject3D *in_captured, Pick3D &io_state) {
	PhysicsDirectSpaceState3D *space = PhysicsSystem3D::get_singleton()->space_get_direct_state(find_world_3d()->get_space());
	if (!space) {
		return;
	}

	PS3DT::RayParameters query;
	query.from = camera_3d->project_ray_origin(in_pick.position);
	query.to = query.from + camera_3d->project_ray_normal(in_pick.position) * camera_3d->get_far();
	query.collide_with_areas = true;
	query.pick_ray = true;

	PS3DT::RayResult &result = io_state.result;
	const bool hit = space->intersect_ray(query, result);
	CollisionObject3D *object = hit && result.collider_id.is_valid() ? ObjectRegistry::get_instance<CollisionObject3D>(result.collider_id) : nullptr;
	ObjectID found;
	if (object && object->can_run()) {
		found = result.collider_id;
		if (!in_captured) {
			io_state.last_object = object;
			io_state.last_id = found;
			_capture_on_press(object, in_pick, found);
		}
	}

	if (in_pick.is_mouse && found != physics_object_over) {
		_move_physics_object_over(object, found);
	}
	CollisionObject3D *receiver = in_captured ? in_captured : (found.is_valid() ? object : nullptr);
	if (receiver) {
		_collision_object_3d_input_event(receiver, camera_3d, in_pick.event, result.position, result.normal, result.shape);
	}
}

void Viewport::_pick_3d(const PickEvent &in_pick, Pick3D &io_state) {
	CollisionObject3D *captured = physics_object_capture.is_valid() ? ObjectRegistry::get_instance<CollisionObject3D>(physics_object_capture) : nullptr;
	_update_pick_capture(captured, in_pick, io_state);

	if (in_pick.position == io_state.last_position) {
		_repeat_pick_3d(in_pick, io_state);
	} else if (camera_3d) {
		_ray_pick_3d(in_pick, captured, io_state);
		io_state.last_position = in_pick.position;
	}
}
#endif // PHYSICS_SPATIAL_DISABLED

bool Viewport::_is_rendering_stereo() const {
#ifndef XR_DISABLED
	if (use_xr && XRSystem::get_singleton() != nullptr) {
		const Ref<XRInterface> xr = XRSystem::get_singleton()->get_primary_interface();
		return xr.is_valid() && xr->is_initialized() && xr->get_view_count() > 1;
	}
#endif // XR_DISABLED
	return false;
}

// Objects and the camera can move under a still mouse, so a frame with no mouse
// event makes one up.
bool Viewport::_needs_passive_hover() const {
	// Nothing hovers through a control, or through a container told to ignore
	// the mouse.
	const SubViewportContainer *container = Object::cast_to<SubViewportContainer>(get_parent());
	if (gui.mouse_over.is_valid() || (container && container->get_mouse_filter_with_override() == Control::MOUSE_FILTER_IGNORE)) {
		return false;
	}
	for (const Ref<InputEvent> &event : physics_picking_events) {
		if (Object::cast_to<InputEventMouse>(*event)) {
			return false;
		}
	}
	return true;
}

// Unchanged positions are dropped later, so this does not flood any object.
Ref<InputEvent> Viewport::_make_passive_hover_event() const {
	Ref<InputEventMouseMotion> motion;
	motion.instantiate();

	Input *input = Input::get_singleton();
	motion->set_device(InputEvent::DEVICE_ID_INTERNAL);
	motion->set_position(get_mouse_position());
	motion->set_global_position(motion->get_position());
	motion->set_alt_pressed(input->is_key_pressed(Key::ALT));
	motion->set_shift_pressed(input->is_key_pressed(Key::SHIFT));
	motion->set_ctrl_pressed(input->is_key_pressed(Key::CTRL));
	motion->set_meta_pressed(input->is_key_pressed(Key::META));
	motion->set_button_mask(input->get_mouse_button_mask());
	return motion;
}

void Viewport::_drain_picking_events() {
#ifndef PHYSICS_PLANAR_DISABLED
	PhysicsDirectSpaceState2D *space_2d = PhysicsSystem2D::get_singleton()->space_get_direct_state(find_world_2d()->get_space());
#endif // PHYSICS_PLANAR_DISABLED
#ifndef PHYSICS_SPATIAL_DISABLED
	Pick3D state_3d;
#endif // PHYSICS_SPATIAL_DISABLED

	while (physics_picking_events.size()) {
		_reset_input_handled();
		const PickEvent pick(physics_picking_events.front()->get());
		physics_picking_events.pop_front();

#ifndef PHYSICS_PLANAR_DISABLED
		if (space_2d) {
			_pick_2d(space_2d, pick);
		}
#endif // PHYSICS_PLANAR_DISABLED
#ifndef PHYSICS_SPATIAL_DISABLED
		if (!(physics_object_picking_first_only && is_input_handled())) {
			_pick_3d(pick, state_3d);
		}
#endif // PHYSICS_SPATIAL_DISABLED
	}
}

void Viewport::_process_picking() {
	if (!is_inside_stage() || !physics_object_picking) {
		return;
	}
	if (Object::cast_to<Window>(this) && Input::get_singleton()->get_mouse_mode() == Input::MouseMode::MOUSE_MODE_CAPTURED) {
		return;
	}
	// Nothing is picked while the mouse is outside, or over an embedded window.
	if (!gui.mouse_in_viewport || gui.subwindow_over) {
		physics_picking_events.clear();
		return;
	}
	if (_is_rendering_stereo()) {
		PRINT_WARNING_ONCE("Object picking can't be used when stereo rendering, this will be turned off!");
		physics_object_picking = false;
		return;
	}

	_drop_physics_mouseover(true);
	if (_needs_passive_hover()) {
		physics_picking_events.push_back(_make_passive_hover_event());
	}
	_drain_picking_events();
}
#endif // !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)

RID Viewport::get_viewport_rid() const {
	ERR_READ_THREAD_GUARD_V(RID());
	return viewport;
}

// Embedded windows redraw their frames after the frame's other changes.
void Viewport::_queue_sub_window_updates() {
	for (int i = 0; i < gui.sub_windows.size(); i++) {
		Window *window = gui.sub_windows[i].window;
		if (window) {
			window->_update_viewport_size();
			member_callable(this, &Viewport::_sub_window_update).call_deferred(window);
		}
	}
}

void Viewport::update_canvas_items() {
	ERR_MAIN_THREAD_GUARD;
	if (!is_inside_stage()) {
		return;
	}
	if (is_embedding_subwindows()) {
		_queue_sub_window_updates();
	}
	_update_canvas_items(this);
}

void Viewport::set_use_oversampling(bool in_oversampling) {
	ERR_MAIN_THREAD_GUARD;
	if (use_font_oversampling == in_oversampling) {
		return;
	}
	use_font_oversampling = in_oversampling;
	_set_size(_get_size(), _get_view_count(), _get_size_2d_override(), _is_size_allocated());
}

bool Viewport::is_using_oversampling() const {
	ERR_READ_THREAD_GUARD_V(false);
	return use_font_oversampling;
}

void Viewport::set_oversampling_override(float in_oversampling) {
	ERR_MAIN_THREAD_GUARD;
	if (font_oversampling_override == in_oversampling) {
		return;
	}
	font_oversampling_override = in_oversampling;
	_set_size(_get_size(), _get_view_count(), _get_size_2d_override(), _is_size_allocated());
}

float Viewport::get_oversampling_override() const {
	ERR_READ_THREAD_GUARD_V(0.0);
	return font_oversampling_override;
}

// Fonts and vector textures are rasterized at the scale they end up on screen.
float Viewport::_get_oversampling_for(bool in_stretches, const Size2 &in_scale) const {
	if (!use_font_oversampling) {
		return 1.0;
	}
	if (font_oversampling_override > 0.0) {
		return font_oversampling_override;
	}
	return in_stretches ? MAX(in_scale.x, in_scale.y) : 1.0;
}

void Viewport::_set_font_oversampling(float in_oversampling) {
	if (in_oversampling == font_oversampling) {
		return;
	}
	TS->reference_oversampling_level(in_oversampling);
	TS->unreference_oversampling_level(font_oversampling);
	DPITexture::reference_scaling_level(in_oversampling);
	DPITexture::unreference_scaling_level(font_oversampling);
	font_oversampling = in_oversampling;
}

void Viewport::_keep_sub_windows_inside() {
	const Rect2i limit = get_visible_rect();
	for (int i = 0; i < gui.sub_windows.size(); ++i) {
		Window *window = gui.sub_windows[i].window;
#ifdef TOOLS_ENABLED
		if (!is_part_of_edited_scene() && window->is_part_of_edited_scene()) {
			continue;
		}
#endif
		if (!window->is_clamped_to_embedder()) {
			continue;
		}
		const Rect2i current = Rect2i(window->position, window->size);
		const Rect2i fitted = window->fit_rect_in_parent(current, limit);
		if (fitted != current) {
			window->set_position(fitted.position);
			window->set_size(fitted.size);
		}
	}
}

bool Viewport::_set_size(const Size2i &in_size_arg, const int in_view_count, const Size2 &in_size_2d_override, bool in_allocated) {
	const bool stretches = is_size_2d_override_stretch_enabled() && in_size_2d_override.width > 0 && in_size_2d_override.height > 0;
	Size2 scale = Size2(1, 1);
	Transform2D stretch;
	if (stretches) {
		scale = Size2(in_size_arg) / in_size_2d_override;
		stretch.scale(scale);
	}
	const float oversampling = _get_oversampling_for(stretches, scale);

	const Size2i new_size = in_size_arg.maxi(2);
	const bool same_target = size == new_size && view_count == in_view_count && size_allocated == in_allocated;
	const bool same_scale = stretch_transform == stretch && in_size_2d_override == size_2d_override && oversampling == font_oversampling;
	if (same_target && same_scale) {
		return false;
	}

	_set_font_oversampling(oversampling);
	size = new_size;
	view_count = in_view_count;
	size_allocated = in_allocated;
	size_2d_override = in_size_2d_override;
	stretch_transform = stretch;

	if (in_allocated) {
		RS::get_singleton()->viewport_set_size(viewport, size.width, size.height, view_count);
	} else {
		RS::get_singleton()->viewport_set_size(viewport, 0, 0, 0);
	}

	_update_global_transform();
	update_configuration_warnings();
	update_canvas_items();

	for (ViewportTexture *texture : viewport_textures) {
		texture->emit_changed();
	}
	emit_signal(CACHED_NAME("size_changed"));

	_keep_sub_windows_inside();
	return true;
}

void Viewport::_check_xr_size() {
#ifndef XR_DISABLED
	// If our viewport has the use_xr flag set, our size and layout is managed by the XRSystem.
	if (use_xr && XRSystem::get_singleton() != nullptr) {
		Ref<XRInterface> xr_interface = XRSystem::get_singleton()->get_primary_interface();
		if (xr_interface.is_valid() && xr_interface->is_initialized()) {
			Size2 xr_size = xr_interface->get_render_target_size();
			int xr_view_count = xr_interface->get_view_count();

			_set_size((Size2i)xr_size, xr_view_count, Size2i(0, 0), true);
		} else {
			// Set to default and prevent rendering for now (unless in editor, so we get a preview).
			bool is_editor = Engine::get_singleton()->is_editor_hint();
			_set_size(is_editor ? Size2i(512, 512) : Size2i(0, 0), is_editor ? 1 : 0, Size2i(0, 0), false);
		}
	}
#endif // XR_DISABLED
}

Size2i Viewport::_get_size() const {
	return size;
}

Size2 Viewport::_get_size_2d_override() const {
	return size_2d_override;
}

int Viewport::_get_view_count() const {
	return view_count;
}

bool Viewport::_is_size_allocated() const {
	return size_allocated;
}

Rect2 Viewport::get_visible_rect() const {
	ERR_READ_THREAD_GUARD_V(Rect2());
	if (size_2d_override != Size2()) {
		return Rect2(Point2(), size_2d_override);
	}
	// Without a size of its own a viewport covers the window.
	if (size == Size2i()) {
		return Rect2(Point2(), DisplaySystem::get_singleton()->window_get_size());
	}
	return Rect2(Point2(), size);
}

void Viewport::canvas_parent_mark_dirty(Entity *in_node_arg) {
	ERR_MAIN_THREAD_GUARD;
	bool request_update = gui.canvas_parents_with_dirty_order.is_empty();
	gui.canvas_parents_with_dirty_order.insert(in_node_arg->get_instance_id());
	if (request_update) {
		member_callable(this, &Viewport::_process_dirty_canvas_parent_orders).call_deferred();
	}
}

void Viewport::set_canvas_transform(const Transform2D &in_transform) {
	ERR_MAIN_THREAD_GUARD;
	canvas_transform = in_transform;

	// Outside the stage no canvas is attached. Entering applies the stored value.
	if (is_inside_stage()) {
		RenderingSystem::get_singleton()->viewport_set_canvas_transform(viewport, find_world_2d()->get_canvas(), canvas_transform);
	}
}

Transform2D Viewport::get_canvas_transform() const {
	ERR_READ_THREAD_GUARD_V(Transform2D());
	return canvas_transform;
}

void Viewport::_update_global_transform() {
	Transform2D sxform = stretch_transform * global_canvas_transform;

	RenderingSystem::get_singleton()->viewport_set_global_canvas_transform(viewport, sxform);
}

void Viewport::set_global_canvas_transform(const Transform2D &in_transform) {
	ERR_MAIN_THREAD_GUARD;
	global_canvas_transform = in_transform;

	_update_global_transform();
}

Transform2D Viewport::get_global_canvas_transform() const {
	ERR_READ_THREAD_GUARD_V(Transform2D());
	return global_canvas_transform;
}

void Viewport::_canvas_layer_add(CanvasLayer *in_canvas_layer) {
	canvas_layers.insert(in_canvas_layer);
}

void Viewport::_canvas_layer_remove(CanvasLayer *in_canvas_layer) {
	canvas_layers.erase(in_canvas_layer);
}

void Viewport::set_transparent_background(bool in_enable) {
	ERR_MAIN_THREAD_GUARD;
	transparent_bg = in_enable;
	RS::get_singleton()->viewport_set_transparent_background(viewport, in_enable);
}

bool Viewport::has_transparent_background() const {
	ERR_READ_THREAD_GUARD_V(false);
	return transparent_bg;
}

void Viewport::set_use_hdr_2d(bool in_enable) {
	ERR_MAIN_THREAD_GUARD;
	use_hdr_2d = in_enable;
	RS::get_singleton()->viewport_set_use_hdr_2d(viewport, in_enable);
}

bool Viewport::is_using_hdr_2d() const {
	ERR_READ_THREAD_GUARD_V(false);
	return use_hdr_2d;
}

void Viewport::set_world_2d(const Ref<World2D> &in_world_2d) {
	ERR_MAIN_THREAD_GUARD;
	if (world_2d == in_world_2d) {
		return;
	}
	if (is_inside_stage()) {
		RenderingSystem::get_singleton()->viewport_remove_canvas(viewport, current_canvas);
	}
	const bool had_world = world_2d.is_valid();
	if (had_world) {
		world_2d->remove_viewport(this);
	}

	if (in_world_2d.is_null()) {
		PRINT_WARNING("Invalid world_2d");
		world_2d.instantiate();
	} else {
		world_2d = in_world_2d;
		if (had_world && is_inside_stage()) {
			_propagate_world_2d_changed(this);
		}
	}

	world_2d->register_viewport(this);
	_update_audio_listener_2d();
	if (is_inside_stage()) {
		current_canvas = find_world_2d()->get_canvas();
		RenderingSystem::get_singleton()->viewport_attach_canvas(viewport, current_canvas);
		RenderingSystem::get_singleton()->viewport_set_canvas_transform(viewport, current_canvas, canvas_transform);
	}
}

// A viewport without a world of its own shares the one around it.
Ref<World2D> Viewport::find_world_2d() const {
	ERR_READ_THREAD_GUARD_V(Ref<World2D>());
	if (world_2d.is_valid() || !parent) {
		return world_2d;
	}
	return parent->find_world_2d();
}

// Reaches the whole subtree, except a sub viewport that no container shows.
void Viewport::_propagate_drag_notification(Entity *in_node_arg, int in_what) {
	in_node_arg->notification(in_what);
	const bool is_container = Object::cast_to<SubViewportContainer>(in_node_arg);
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		Entity *child = in_node_arg->get_child(i);
		if (is_container || !Object::cast_to<SubViewport>(child)) {
			_propagate_drag_notification(child, in_what);
		}
	}
}

Ref<World2D> Viewport::get_world_2d() const {
	ERR_READ_THREAD_GUARD_V(Ref<World2D>());
	return world_2d;
}

Transform2D Viewport::get_stretch_transform() const {
	return stretch_transform;
}

Transform2D Viewport::get_final_transform() const {
	ERR_READ_THREAD_GUARD_V(Transform2D());
	return stretch_transform * global_canvas_transform;
}

void Viewport::_update_canvas_items(Entity *in_node_arg) {
	if (in_node_arg != this) {
		Window *w = Object::cast_to<Window>(in_node_arg);
		if (w && (!w->is_inside_stage() || !w->is_embedded())) {
			return;
		}

		CanvasItem *ci = Object::cast_to<CanvasItem>(in_node_arg);
		if (ci) {
			ci->queue_redraw();
		}
	}

	int cc = in_node_arg->get_child_count();

	for (int i = 0; i < cc; i++) {
		_update_canvas_items(in_node_arg->get_child(i));
	}
}

Ref<ViewportTexture> Viewport::get_texture() const {
	ERR_READ_THREAD_GUARD_V(Ref<ViewportTexture>());
	return default_texture;
}

void Viewport::set_positional_shadow_atlas_size(int in_size_arg) {
	ERR_MAIN_THREAD_GUARD;
	positional_shadow_atlas_size = in_size_arg;
	RS::get_singleton()->viewport_set_positional_shadow_atlas_size(viewport, in_size_arg, positional_shadow_atlas_16_bits);
}

int Viewport::get_positional_shadow_atlas_size() const {
	ERR_READ_THREAD_GUARD_V(0);
	return positional_shadow_atlas_size;
}

void Viewport::set_positional_shadow_atlas_16_bits(bool in_16_bits) {
	ERR_MAIN_THREAD_GUARD;
	if (positional_shadow_atlas_16_bits == in_16_bits) {
		return;
	}

	positional_shadow_atlas_16_bits = in_16_bits;
	RS::get_singleton()->viewport_set_positional_shadow_atlas_size(viewport, positional_shadow_atlas_size, positional_shadow_atlas_16_bits);
}

bool Viewport::get_positional_shadow_atlas_16_bits() const {
	ERR_READ_THREAD_GUARD_V(false);
	return positional_shadow_atlas_16_bits;
}
void Viewport::set_positional_shadow_atlas_quadrant_subdiv(int in_quadrant, PositionalShadowAtlasQuadrantSubdiv in_subdiv) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX(in_quadrant, 4);
	RETURN_IF_BAD_INDEX(in_subdiv, SHADOW_ATLAS_QUADRANT_SUBDIV_MAX);

	if (positional_shadow_atlas_quadrant_subdiv[in_quadrant] == in_subdiv) {
		return;
	}

	positional_shadow_atlas_quadrant_subdiv[in_quadrant] = in_subdiv;
	static const int subdiv[SHADOW_ATLAS_QUADRANT_SUBDIV_MAX] = { 0, 1, 4, 16, 64, 256, 1024 };

	RS::get_singleton()->viewport_set_positional_shadow_atlas_quadrant_subdivision(viewport, in_quadrant, subdiv[in_subdiv]);
}

Viewport::PositionalShadowAtlasQuadrantSubdiv Viewport::get_positional_shadow_atlas_quadrant_subdiv(int in_quadrant) const {
	ERR_READ_THREAD_GUARD_V(SHADOW_ATLAS_QUADRANT_SUBDIV_DISABLED);
	RETURN_VALUE_IF_BAD_INDEX(in_quadrant, 4, SHADOW_ATLAS_QUADRANT_SUBDIV_DISABLED);
	return positional_shadow_atlas_quadrant_subdiv[in_quadrant];
}

Ref<InputEvent> Viewport::_make_input_local(const Ref<InputEvent> &ev) {
	if (ev.is_null()) {
		return ev;
	}
	const Transform2D to_local = get_final_transform().affine_inverse();
	Ref<InputEventMouse> mouse = ev;
	if (mouse.is_null()) {
		return ev->xformed_by(to_local);
	}
	mouse = mouse->xformed_by(to_local);
	// Transforming leaves the global position alone.
	mouse->set_global_position(mouse->get_position());
	return mouse;
}

Vector2 Viewport::get_mouse_position() const {
	ERR_READ_THREAD_GUARD_V(Vector2());
	// Away from the main window only the last event says where the mouse is.
	if (get_section_root_viewport() != Stage::get_singleton()->get_root()) {
		return gui.last_mouse_pos;
	}

	const DisplaySystem *display = DisplaySystem::get_singleton();
	if (!display->has_feature(DisplaySystemEnums::FEATURE_MOUSE) || display->has_feature(DisplaySystemEnums::FEATURE_EMBEDDED)) {
		// An emulated mouse exists only in Input.
		return get_screen_transform_internal().affine_inverse().xform(Input::get_singleton()->get_mouse_position());
	}
	const Transform2D to_screen = get_screen_transform_internal(true);
	// A minimized window has no way back from the screen.
	return to_screen.determinant() == 0 ? Vector2() : to_screen.affine_inverse().xform(display->mouse_get_position());
}

void Viewport::warp_mouse(const Vector2 &in_position) {
	ERR_MAIN_THREAD_GUARD;
	Input::get_singleton()->warp_mouse(get_screen_transform_internal().xform(in_position));
}

// Undoes the jump of an earlier warp in one axis of a relative motion. Warps
// keep no state, so motion over half the length is taken to be that jump.
static real_t unwrap_motion(real_t in_moved, real_t in_length) {
	const real_t half = (in_moved >= 0.0f ? 1 : -1) * in_length * 0.5f;
	return Math::fmod(in_moved + half, in_length) - half;
}

// Keeps the mouse inside a rectangle by jumping it to the other side. Returns
// the motion without the jump. Everything is in viewport coordinates.
Point2 Viewport::wrap_mouse_in_rect(const Vector2 &in_relative, const Rect2 &in_rect_arg) {
	const Point2 inside = get_mouse_position() - in_rect_arg.position;
	const Point2 wrapped(Math::fposmod(inside.x, in_rect_arg.size.x), Math::fposmod(inside.y, in_rect_arg.size.y));
	if (wrapped != inside) {
		warp_mouse(wrapped + in_rect_arg.position);
	}
	return Point2(unwrap_motion(in_relative.x, in_rect_arg.size.x), unwrap_motion(in_relative.y, in_rect_arg.size.y));
}

void Viewport::_gui_sort_roots() {
	if (!gui.roots_order_dirty) {
		return;
	}

	gui.roots.sort_custom<Control::CComparator>();

	gui.roots_order_dirty = false;
}

void Viewport::_gui_cancel_tooltip() {
	gui.tooltip_control = nullptr;
	gui.tooltip_text = "";

	if (gui.tooltip_timer.is_valid()) {
		gui.tooltip_timer->release_connections();
		gui.tooltip_timer = Ref<StageTimer>();
	}
	if (gui.tooltip_popup) {
		gui.tooltip_popup->queue_destroy();
	}
}

String Viewport::_gui_get_tooltip(Control *in_control, const Vector2 &in_pos_arg, Control **out_tooltip_owner) {
	Vector2 pos = in_pos_arg;
	String tooltip;

	while (in_control) {
		tooltip = in_control->get_tooltip(pos);

		if (out_tooltip_owner) {
			*out_tooltip_owner = in_control;
		}

		// If we found a tooltip, we stop here.
		if (!tooltip.is_empty()) {
			break;
		}

		// Otherwise, we check parent controls unless some conditions prevent it.

		if (in_control->get_mouse_filter_with_override() == Control::MOUSE_FILTER_STOP) {
			break;
		}
		if (in_control->is_set_as_top_level()) {
			break;
		}

		// Transform cursor pos for parent control.
		pos = in_control->get_transform().xform(pos);

		in_control = in_control->get_parent_control();
	}

	return tooltip;
}

void Viewport::cancel_tooltip() {
	_gui_cancel_tooltip();
}

void Viewport::show_tooltip(Control *in_control) {
	if (!in_control) {
		return;
	}

	if (gui.tooltip_timer.is_valid()) {
		gui.tooltip_timer->release_connections();
		gui.tooltip_timer = Ref<StageTimer>();
	}
	gui.tooltip_control = in_control;
	gui.tooltip_pos = in_control->get_screen_transform().xform(in_control->get_size() / 2);
	_gui_show_tooltip();
}

// Space between a tooltip card and the screen edge, so the shadow and the card do not touch it.
static constexpr int TOOLTIP_EDGE_MARGIN = 16;

// Keeps one axis of a tooltip on screen. A tooltip past the far edge goes to
// the other side of the cursor, or against the edge when that does not fit.
static real_t fit_tooltip_axis(const Rect2 &in_rect_arg, const Rect2i &in_screen, real_t in_flipped, int in_axis) {
	const real_t start = in_screen.position[in_axis];
	const real_t end = in_screen.position[in_axis] + in_screen.size[in_axis];
	if (in_rect_arg.size[in_axis] + in_rect_arg.position[in_axis] > end) {
		return in_flipped < start ? end - in_rect_arg.size[in_axis] : in_flipped;
	}
	return MAX(in_rect_arg.position[in_axis], start);
}

Rect2 Viewport::_gui_tooltip_rect_at_cursor(const Size2 &in_size_arg, const Rect2i &in_visible, real_t in_scale) const {
	Point2 offset = GET_PROJECT_SETTING_CACHED(Point2, "display/mouse_cursor/tooltip_position_offset");
	offset *= in_scale;
	Rect2 rect(gui.tooltip_pos + offset, in_size_arg);

	// A native popup that fits itself needs no help.
	if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_SELF_FITTING_WINDOWS) && !gui.tooltip_popup->is_embedded()) {
		return rect;
	}
	const Point2 flipped = gui.tooltip_pos - rect.size - offset;
	rect.position.x = fit_tooltip_axis(rect, in_visible, flipped.x, Vector2::AXIS_X);
	rect.position.y = fit_tooltip_axis(rect, in_visible, flipped.y, Vector2::AXIS_Y);
	return rect;
}

Rect2 Viewport::_gui_tooltip_rect_pointing(Control *in_owner, const Size2 &in_size_arg, const Rect2i &in_visible, const Ref<StyleBoxFlat> &in_style) {
	const real_t scale = gui.tooltip_popup->content_scale_factor;
	int radius = 0;
	for (int corner = 0; corner < 4; corner++) {
		radius = MAX(radius, in_style->get_corner_radius(Corner(corner)));
	}

	TooltipPlacement::Request request;
	request.target = in_owner->get_screen_transform().xform(Rect2(Point2(), in_owner->get_size()));
	request.cursor = gui.tooltip_pos;
	request.card = in_size_arg;
	request.visible = in_visible;
	request.arrow = Math::ceil(TooltipArrow::get_height(in_style) * scale);
	request.inset = request.arrow + Math::ceil(radius * scale);
	request.margin = Math::ceil(TOOLTIP_EDGE_MARGIN * scale);
	const TooltipPlacement placement = TooltipPlacement::place(request);

	// The arrow draws in the popup's own units. The window scale enlarges it.
	gui.tooltip_popup->add_child(heap_new(TooltipArrow(placement.side, placement.tip / scale, in_size_arg / scale, in_style)));
	return placement.card;
}

Label *Viewport::_make_tooltip_label(const Control *in_owner) const {
	Label *label = heap_new(Label);
	label->set_theme_type_variation(CACHED_NAME("TooltipLabel"));
	label->set_text(gui.tooltip_text);
	const Point2 local = in_owner->get_global_transform_with_canvas().affine_inverse().xform(gui.last_mouse_pos);
	label->set_auto_translate_mode(in_owner->get_tooltip_auto_translate_mode_at(local));
	return label;
}

// The popup window that holds the tooltip content. A null content gets a label.
void Viewport::_build_tooltip_popup(Control *in_owner, Control *in_content) {
	PopupPanel *panel = heap_new(PopupPanel);
	panel->set_theme_type_variation(CACHED_NAME("TooltipPanel"));

	if (!in_content) {
		gui.tooltip_label = _make_tooltip_label(in_owner);
		in_content = gui.tooltip_label;
		panel->connect(SCENE_NAME(mouse_entered), member_callable(this, &Viewport::_gui_cancel_tooltip));
	}
	in_content->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);

	panel->set_flag(Window::FLAG_NO_FOCUS, true);
	panel->set_flag(Window::FLAG_POPUP, false);
	panel->set_flag(Window::FLAG_MOUSE_PASSTHROUGH, true);
	panel->set_wrap_controls(true);
	panel->set_default_canvas_item_texture_filter(get_default_canvas_item_texture_filter());
	panel->set_default_canvas_item_texture_repeat(get_default_canvas_item_texture_repeat());
	panel->add_child(in_content);
	panel->gui_parent = this;

	gui.tooltip_popup = panel;
	in_owner->add_child(panel);
}

void Viewport::_place_tooltip_popup(Control *in_owner) {
	Window *popup = gui.tooltip_popup;
	Window *window = Object::cast_to<Window>(popup->get_embedder());
	if (!window) {
		window = popup->get_parent_visible_window();
	}

	const Size2 base_scale = get_popup_base_transform().get_scale();
	const real_t scale = MIN(base_scale.x, base_scale.y);
	Rect2i visible;
	if (popup->is_embedded()) {
		visible = popup->get_embedder()->get_visible_rect();
	} else {
		visible = window->get_usable_parent_rect();
	}
	popup->content_scale_factor = scale;
	Size2 card_size = popup->get_contents_minimum_size() * scale;
	card_size = card_size.ceil().min(popup->get_max_size());

	// A card style whose shadow leaves a margin has room for an arrow. A popup
	// only keeps that margin when it can draw transparent.
	const Ref<StyleBoxFlat> card_style = popup->get_theme_stylebox(SCENE_NAME(panel));
	const bool has_arrow_room = TooltipArrow::get_height(card_style) > 0 && (DisplaySystem::get_singleton()->is_window_transparency_available() || popup->is_embedded());
	const Rect2 rect = has_arrow_room ? _gui_tooltip_rect_pointing(in_owner, card_size, visible, card_style) : _gui_tooltip_rect_at_cursor(card_size, visible, scale);

	const DisplaySystemEnums::WindowID active_popup = DisplaySystem::get_singleton()->window_get_active_popup();
	if (active_popup == DisplaySystemEnums::INVALID_WINDOW_ID || active_popup == window->get_window_id()) {
		popup->popup(rect);
	}
	popup->child_controls_changed();
}

void Viewport::_gui_show_tooltip() {
	if (!gui.tooltip_control) {
		return;
	}

	Control *owner = nullptr;
	const Point2 local = gui.tooltip_control->get_global_transform_with_canvas().affine_inverse().xform(gui.last_mouse_pos);
	gui.tooltip_text = _gui_get_tooltip(gui.tooltip_control, local, &owner).strip_edges();

	// A control can build its own content. A hidden one means it shows its own
	// tooltip some other way.
	Control *content = owner->make_custom_tooltip(gui.tooltip_text);
	if (content && !content->is_visible()) {
		heap_delete(content);
		return;
	}
	if (!content && gui.tooltip_text.is_empty()) {
		return;
	}

	if (gui.tooltip_popup) {
		heap_delete(gui.tooltip_popup);
		gui.tooltip_popup = nullptr;
	}
	_build_tooltip_popup(owner, content);
	_place_tooltip_popup(owner);
}

// Input that lands on a point, so a mouse filter can stop it.
static bool is_pointer_input(const Ref<InputEvent> &in_event) {
	return Object::cast_to<InputEventMouse>(*in_event) || Object::cast_to<InputEventScreenDrag>(*in_event) || Object::cast_to<InputEventScreenTouch>(*in_event);
}

static bool is_wheel_turn(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_null()) {
		return false;
	}
	const MouseButton index = button->get_button_index();
	return index == MouseButton::WHEEL_UP || index == MouseButton::WHEEL_DOWN || index == MouseButton::WHEEL_LEFT || index == MouseButton::WHEEL_RIGHT;
}

// Offers the event to the control and then to its ancestors, until one stops it.
void Viewport::_gui_call_input(Control *in_control, const Ref<InputEvent> &in_input) {
	const bool is_pointer = is_pointer_input(in_input);
	const bool is_wheel = is_wheel_turn(in_input);
	Ref<InputEvent> event = in_input;

	for (CanvasItem *item = in_control; item; item = item->get_parent_item()) {
		Control *control = Object::cast_to<Control>(item);
		if (control) {
			if (control->get_mouse_filter_with_override() != Control::MOUSE_FILTER_IGNORE) {
				control->_call_gui_input(event);
			}
			if (!control->is_inside_stage() || control->is_set_as_top_level()) {
				return;
			}
			// A stopping control ends pointer input. It can let the wheel through.
			if (control->get_mouse_filter_with_override() == Control::MOUSE_FILTER_STOP && is_pointer && !(is_wheel && control->data.force_pass_scroll_events)) {
				set_input_as_handled();
				return;
			}
		}
		// A child control, or picking in a sub viewport, may have taken it.
		if (is_input_handled() || item->is_set_as_top_level()) {
			return;
		}
		event = event->xformed_by(item->get_transform());
	}
}

// Looks at this viewport's own controls. The caller first rules out an
// embedded window at the point.
Control *Viewport::gui_find_control(const Point2 &in_global) {
	ERR_MAIN_THREAD_GUARD_V(nullptr);

	_gui_sort_roots();

	// The last root draws on top, so it is asked first.
	for (List<Control *>::Element *element = gui.roots.back(); element; element = element->prev()) {
		Control *root = element->get();
		if (!root->is_visible_in_stage()) {
			continue;
		}
		const CanvasItem *above = root->get_parent_item();
		const Transform2D base = above ? above->get_global_transform_with_canvas() : root->get_canvas_transform();
		Control *found = _gui_find_control_at_pos(root, in_global, base);
		if (found) {
			return found;
		}
	}
	return nullptr;
}

Control *Viewport::_gui_find_control_in_children(CanvasItem *in_node_arg, const Point2 &in_global, const Transform2D &in_xform) {
	for (int i = in_node_arg->get_child_count() - 1; i >= 0; i--) {
		CanvasItem *child = Object::cast_to<CanvasItem>(in_node_arg->get_child(i));
		if (!child || child->is_set_as_top_level()) {
			continue;
		}
		Control *found = _gui_find_control_at_pos(child, in_global, in_xform);
		if (found) {
			return found;
		}
	}
	return nullptr;
}

// Whether the control itself takes the point. The drag preview never does.
bool Viewport::_gui_takes_point(const Control *in_control, const Point2 &in_local) {
	if (in_control->get_mouse_filter_with_override() == Control::MOUSE_FILTER_IGNORE || !in_control->has_point(in_local)) {
		return false;
	}
	const Control *preview = _gui_get_drag_preview();
	return !preview || (in_control != preview && !preview->is_ancestor_of(in_control));
}

Control *Viewport::_gui_find_control_at_pos(CanvasItem *in_node_arg, const Point2 &in_global, const Transform2D &in_xform) {
	if (!in_node_arg->is_visible()) {
		return nullptr;
	}
	const Transform2D matrix = in_xform * in_node_arg->get_transform();
	// A collapsed transform has no inside to hit.
	if (matrix.determinant() == 0.0f) {
		return nullptr;
	}

	Control *control = Object::cast_to<Control>(in_node_arg);
	if (!control || !control->is_clipping_contents() || control->has_point(matrix.affine_inverse().xform(in_global))) {
		Control *found = _gui_find_control_in_children(in_node_arg, in_global, matrix);
		if (found) {
			return found;
		}
	}
	return control && _gui_takes_point(control, matrix.affine_inverse().xform(in_global)) ? control : nullptr;
}

bool Viewport::_gui_drop(Control *in_at_control, Point2 in_at_pos, bool in_just_check) {
	const Viewport *section_root = get_section_root_viewport();

	// The control under the mouse is asked first, then its ancestors.
	for (CanvasItem *item = in_at_control; item; item = item->get_parent_item()) {
		Control *control = Object::cast_to<Control>(item);
		if (control && control->can_drop_data(in_at_pos, section_root->gui.drag_data)) {
			if (!in_just_check) {
				control->drop_data(in_at_pos, section_root->gui.drag_data);
			}
			return true;
		}
		if (control && control->get_mouse_filter_with_override() == Control::MOUSE_FILTER_STOP) {
			return false;
		}
		in_at_pos = item->get_transform().xform(in_at_pos);
		if (item->is_set_as_top_level()) {
			return false;
		}
	}
	return false;
}

// A copy of a positioned event, in the coordinates of the control it goes to.
template <typename T>
static Ref<T> copy_for_control(const Ref<T> &in_event, const Control *in_control) {
	Ref<T> copy = in_event->xformed_by(Transform2D());
	copy->set_position(in_control->get_global_transform_with_canvas().affine_inverse().xform(in_event->get_position()));
	return copy;
}

// A held stick reports motion again and again. Only its first report counts.
static bool is_fresh_press(const Ref<InputEvent> &in_event, const StringName &in_action) {
	if (Object::cast_to<InputEventJoypadMotion>(*in_event)) {
		return in_event->is_action_pressed(in_action) && Input::get_singleton()->is_action_just_pressed_by_event(in_action, in_event);
	}
	return in_event->is_action_pressed(in_action, true, true);
}

static void report_click_to_debugger(const Control *in_control) {
#ifdef DEBUG_ENABLED
	if (EngineDebugger::get_singleton()) {
		const Array clicked = { in_control->get_path(), in_control->get_class() };
		EngineDebugger::get_singleton()->send_message("scene:click_ctrl", clicked);
	}
#endif
}

// Gives the press to a control. The control under the first button keeps every
// later button until all of them are up.
bool Viewport::_try_take_mouse_focus(const Ref<InputEventMouseButton> &in_button) {
	const MouseButtonMask bit = mouse_button_to_mask(in_button->get_button_index());
	if (!gui.mouse_focus_mask.is_empty() && !gui.mouse_focus_mask.has_flag(bit)) {
		if (!gui.mouse_focus) {
			return false;
		}
		gui.mouse_focus_mask.set_flag(bit);
		return true;
	}

	gui.mouse_focus = gui_find_control(in_button->get_position());
	const bool is_left = in_button->get_button_index() == MouseButton::LEFT;
	if (!gui.mouse_focus) {
		// A click hides the focus ring even when the focus stays where it is.
		if (gui.key_focus && is_left && _can_hide_focus_state()) {
			gui.hide_focus = true;
			gui.key_focus->queue_redraw();
		}
		return false;
	}

	gui.mouse_focus_mask.set_flag(bit);
	if (is_left) {
		gui.drag_accum = Vector2();
		gui.drag_attempted = false;
	}
	return true;
}

// Focus goes to the clicked control, or to the first ancestor that takes it.
void Viewport::_focus_clicked_control(Control *in_control) {
	for (CanvasItem *item = in_control; item; item = item->get_parent_item()) {
		Control *control = Object::cast_to<Control>(item);
		if (control && control->_is_focusable()) {
			// Focusing a control the mouse does not hover breaks drags that have
			// another button down.
			if (gui.mouse_over_hierarchy.has(control->get_instance_id())) {
				// A click makes no sound and shows no focus ring.
				control->grab_focus(true);
			}
			return;
		}
		if ((control && control->get_mouse_filter_with_override() == Control::MOUSE_FILTER_STOP) || item->is_set_as_top_level()) {
			return;
		}
	}
}

void Viewport::_gui_press_mouse(const Ref<InputEventMouseButton> &in_button) {
	const MouseButton index = in_button->get_button_index();
	if (gui.dragging && index == MouseButton::RIGHT) {
		_perform_drop();
		set_input_as_handled();
		return;
	}
	if (!_try_take_mouse_focus(in_button)) {
		return;
	}
	ASSERT_IN_DEV_BUILD(gui.mouse_focus);

	const Ref<InputEventMouseButton> local = copy_for_control(in_button, gui.mouse_focus);
	report_click_to_debugger(gui.mouse_focus);
	if (index == MouseButton::LEFT) {
		_focus_clicked_control(gui.mouse_focus);
	}

	// Taking the focus can hide the control, which drops the mouse focus.
	if (gui.mouse_focus && gui.mouse_focus->can_run()) {
		_gui_call_input(gui.mouse_focus, local);
	}
	// A forced drag is dropped by a click.
	if (gui.dragging && index == MouseButton::LEFT) {
		_perform_drop(gui.mouse_focus);
	}
	_gui_cancel_tooltip();
}

void Viewport::_gui_release_mouse(const Ref<InputEventMouseButton> &in_button) {
	if (gui.dragging && in_button->get_button_index() == MouseButton::LEFT) {
		_perform_drop(gui.drag_mouse_over);
	}
	gui.mouse_focus_mask.clear_flag(mouse_button_to_mask(in_button->get_button_index()));

	// Only a press that reached a control has a release to send.
	Control *receiver = gui.mouse_focus;
	if (!receiver) {
		return;
	}
	const Ref<InputEventMouseButton> local = copy_for_control(in_button, receiver);
	// Let go before the call, or a popup opened by the press never sees it end.
	if (gui.mouse_focus_mask.is_empty()) {
		gui.mouse_focus = nullptr;
	}
	if (receiver->can_run()) {
		_gui_call_input(receiver, local);
	}
}

bool Viewport::_try_take_drag_data(Control *in_control, const Point2 &in_origin, Viewport *in_section_root) {
	in_section_root->gui.global_dragging = true;
	in_section_root->gui.drag_data = in_control->get_drag_data(in_control->get_global_transform_with_canvas().affine_inverse().xform(in_origin));
	if (in_section_root->gui.drag_data.get_type() != Variant::NIL) {
		gui.mouse_focus = nullptr;
		gui.mouse_focus_mask.clear();
		gui.dragging = true;
		return true;
	}

	if (_gui_get_drag_preview()) {
		PRINT_ERROR("Don't set a drag preview and return null data. Preview was deleted and drag request ignored.");
		_delete_drag_preview();
	}
	in_section_root->gui.global_dragging = false;
	return false;
}

// Asks the pressed control and then its ancestors for something to drag.
void Viewport::_ask_for_drag_data(const Point2 &in_origin, Viewport *in_section_root) {
	for (CanvasItem *item = gui.mouse_focus; item; item = item->get_parent_item()) {
		Control *control = Object::cast_to<Control>(item);
		if (control) {
			if (_try_take_drag_data(control, in_origin, in_section_root) || control->get_mouse_filter_with_override() == Control::MOUSE_FILTER_STOP) {
				return;
			}
		}
		if (item->is_set_as_top_level()) {
			return;
		}
	}
}

// Moving the held left button far enough starts a drag, once per press.
void Viewport::_start_drag_if_far_enough(const Ref<InputEventMouseMotion> &in_motion, Viewport *in_section_root) {
	if (gui.drag_attempted || !gui.mouse_focus || !in_section_root || in_section_root->gui.global_dragging || !in_motion->get_button_mask().has_flag(MouseButtonMask::LEFT)) {
		return;
	}
	gui.drag_accum += in_motion->get_relative();
	if (gui.drag_accum.length() <= gui.drag_threshold) {
		return;
	}

	_ask_for_drag_data(in_motion->get_position() - gui.drag_accum, in_section_root);
	gui.drag_attempted = true;
	if (gui.dragging) {
		Viewport::_propagate_drag_notification(in_section_root, NOTIFICATION_DRAG_BEGIN);
	}
}

// A shown tooltip stays up while the text under the mouse stays the same.
bool Viewport::_try_keep_tooltip(Control *in_over, const Point2 &in_mouse) {
	if (gui.tooltip_control) {
		const Point2 local = gui.tooltip_control->get_global_transform_with_canvas().affine_inverse().xform(in_mouse);
		if (_gui_get_tooltip(in_over, local).strip_edges() == gui.tooltip_text) {
			return true;
		}
	}
	_gui_cancel_tooltip();
	return false;
}

// Restarts the wait when the mouse reaches a new control or moves over 5 pixels.
void Viewport::_schedule_tooltip(Control *in_over, const Point2 &in_local) {
	const Vector2 on_screen = in_over->get_screen_transform().xform(in_local);
	if (in_over == gui.tooltip_control && gui.tooltip_pos.distance_squared_to(on_screen) <= 25) {
		return;
	}
	if (gui.tooltip_timer.is_valid()) {
		gui.tooltip_timer->release_connections();
	}
	gui.tooltip_control = in_over;
	gui.tooltip_pos = on_screen;
	gui.tooltip_timer = get_stage()->create_timer(gui.tooltip_delay);
	gui.tooltip_timer->set_ignore_time_scale(true);
	gui.tooltip_timer->connect("timeout", member_callable(this, &Viewport::_gui_show_tooltip));
}

// The first shape other than the arrow that a control or an ancestor asks for.
DisplaySystemEnums::CursorShape Viewport::_get_cursor_shape_at(Control *in_control, Point2 in_local) const {
	for (Control *control = in_control; control; control = control->get_parent_control()) {
		Control::CursorShape shape = Control::CURSOR_ARROW;
		if (!gui.mouse_focus_mask.is_empty() || control->has_point(in_local)) {
			shape = control->get_cursor_shape(in_local);
		}
		in_local = control->get_transform().xform(in_local);
		if (shape != Control::CURSOR_ARROW || control->get_mouse_filter_with_override() == Control::MOUSE_FILTER_STOP || control->is_set_as_top_level()) {
			return (DisplaySystemEnums::CursorShape)shape;
		}
	}
	return DisplaySystemEnums::CURSOR_ARROW;
}

// Moves the preview and asks the control under it whether it takes the data.
void Viewport::_move_drag(const Point2 &in_mouse, const Viewport *in_section_root, DisplaySystemEnums::CursorShape &io_cursor) {
	Control *preview = _gui_get_drag_preview();
	if (preview) {
		preview->set_position(preview->get_canvas_transform().affine_inverse().xform(in_mouse));
	}

	gui.drag_mouse_over = in_section_root->gui.target_control;
	if (!gui.drag_mouse_over) {
		return;
	}
	if (!_gui_drop(gui.drag_mouse_over, gui.drag_mouse_over->get_local_mouse_position(), true)) {
		gui.drag_mouse_over = nullptr;
	}
	io_cursor = gui.drag_mouse_over ? DisplaySystemEnums::CURSOR_CAN_DROP : DisplaySystemEnums::CURSOR_FORBIDDEN;
}

// Sends the motion to the control under the mouse, and reads its cursor shape.
void Viewport::_deliver_motion(Control *in_over, const Ref<InputEventMouseMotion> &in_motion, DisplaySystemEnums::CursorShape &io_cursor) {
	const Transform2D localizer = in_over->get_global_transform_with_canvas().affine_inverse();
	const Point2 mouse = in_motion->get_position();
	const Point2 local_pos = localizer.xform(mouse);

	const Ref<InputEventMouseMotion> local = in_motion->xformed_by(Transform2D());
	local->set_global_position(mouse);
	local->set_velocity(localizer.basis_xform(in_motion->get_velocity()));
	local->set_relative(localizer.basis_xform(in_motion->get_relative()));
	local->set_position(local_pos);

	// Tooltips only come up while no button is down.
	if (local->get_button_mask().is_empty()) {
		const bool kept = gui.tooltip_popup && _try_keep_tooltip(in_over, mouse);
		if (!kept && in_over->can_run()) {
			_schedule_tooltip(in_over, local_pos);
		}
	}

	io_cursor = _get_cursor_shape_at(in_over, local_pos);
	if (in_over->can_run()) {
		_gui_call_input(in_over, local);
	}
}

void Viewport::_gui_handle_motion(const Ref<InputEventMouseMotion> &in_motion) {
	const Point2 mouse = in_motion->get_position();
	Viewport *section_root = get_section_root_viewport();
	_start_drag_if_far_enough(in_motion, section_root);

	// A held button keeps the motion with its control.
	Control *over = gui.mouse_focus;
	if (!over && gui.mouse_in_viewport) {
		over = gui_find_control(mouse);
	}

	DisplaySystemEnums::CursorShape cursor = (DisplaySystemEnums::CursorShape)Input::get_singleton()->get_default_cursor_shape();
	if (over) {
		_deliver_motion(over, in_motion, cursor);
	}
	// The viewport where the drag started drives it.
	if (gui.dragging) {
		_move_drag(mouse, section_root, cursor);
	}

	// A container leaves the cursor to the viewport inside it.
	const bool owns_cursor = gui.dragging || (!section_root->gui.global_dragging && !Object::cast_to<SubViewportContainer>(over));
	if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_CURSOR_SHAPE) && owns_cursor) {
		DisplaySystem::get_singleton()->cursor_set_shape(cursor);
	}
}

// Returns whether the touch is used up. A finger stays with the control it
// first landed on.
bool Viewport::_try_deliver_touch(const Ref<InputEventScreenTouch> &in_touch) {
	const int finger = in_touch->get_index();
	if (in_touch->is_pressed()) {
		Control *over = gui_find_control(in_touch->get_position());
		if (!over) {
			return false;
		}
		gui.touch_focus[finger] = over->get_instance_id();
		if (over->can_run()) {
			_gui_call_input(over, copy_for_control(in_touch, over));
		}
		return true;
	}

	const ObjectID held = gui.touch_focus[finger];
	Control *over = held.is_valid() ? ObjectRegistry::get_instance<Control>(held) : nullptr;
	if (over && over->can_run()) {
		_gui_call_input(over, copy_for_control(in_touch, over));
	}
	gui.touch_focus.erase(finger);
	return true;
}

bool Viewport::_try_deliver_gesture(const Ref<InputEventGesture> &in_gesture) {
	_gui_cancel_tooltip();

	Control *over = gui_find_control(in_gesture->get_position());
	if (!over) {
		return false;
	}
	if (over->can_run()) {
		_gui_call_input(over, copy_for_control(in_gesture, over));
	}
	return true;
}

bool Viewport::_try_deliver_screen_drag(const Ref<InputEventScreenDrag> &in_drag) {
	const ObjectID held = gui.touch_focus[in_drag->get_index()];
	Control *over = held.is_valid() ? ObjectRegistry::get_instance<Control>(held) : nullptr;
	if (!over) {
		over = gui_find_control(in_drag->get_position());
	}
	if (!over) {
		return false;
	}
	if (over->can_run()) {
		const Transform2D localizer = over->get_global_transform_with_canvas().affine_inverse();
		const Ref<InputEventScreenDrag> local = copy_for_control(in_drag, over);
		local->set_velocity(localizer.basis_xform(in_drag->get_velocity()));
		local->set_relative(localizer.basis_xform(in_drag->get_relative()));
		_gui_call_input(over, local);
	}
	return true;
}

// Touches, gestures and screen drags. Returns whether a control used it.
bool Viewport::_try_deliver_touch_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventScreenTouch> touch = in_event;
	if (touch.is_valid()) {
		return _try_deliver_touch(touch);
	}
	const Ref<InputEventGesture> gesture = in_event;
	if (gesture.is_valid()) {
		return _try_deliver_gesture(gesture);
	}
	const Ref<InputEventScreenDrag> drag = in_event;
	return drag.is_valid() && _try_deliver_screen_drag(drag);
}

// Escape cancels a drag first, then a tooltip. Returns whether that used it up.
bool Viewport::_try_cancel_with_escape(const Ref<InputEvent> &in_event) {
	if (!in_event->is_action_pressed(CACHED_NAME("ui_cancel"))) {
		return false;
	}
	if (gui.dragging && Input::get_singleton()->is_action_just_pressed(CACHED_NAME("ui_cancel"))) {
		_perform_drop();
		set_input_as_handled();
		return true;
	}

	Control *tooltip_control = gui.tooltip_control;
	_gui_cancel_tooltip();
	if (!gui.tooltip_popup) {
		return false;
	}
	// Some platforms report a motion when the popup goes. Remembering the
	// control keeps that motion from starting the tooltip again.
	gui.tooltip_control = tooltip_control;
	// Nothing else reacts, so Escape over a tooltip does not also deselect.
	set_input_as_handled();
	return true;
}

// The control keyboard navigation starts from while none has the focus.
Control *Viewport::_find_first_root_control() const {
	for (int i = 0; i < get_child_count(true); i++) {
		Control *control = Object::cast_to<Control>(get_child(i, true));
		if (control && control->is_visible_in_stage() && !control->is_set_as_top_level()) {
			return control;
		}
	}
	return nullptr;
}

void Viewport::_navigate_focus(Control *in_from, const Ref<InputEvent> &in_event) {
	Control *next = nullptr;
	bool is_navigation = false;
	if (is_fresh_press(in_event, CACHED_NAME("ui_focus_next"))) {
		next = in_from->find_next_valid_focus();
		is_navigation = true;
	}
	if (is_fresh_press(in_event, CACHED_NAME("ui_focus_prev"))) {
		next = in_from->find_prev_valid_focus();
		is_navigation = true;
	}
	if (is_fresh_press(in_event, CACHED_NAME("ui_accessibility_drag_and_drop"))) {
		if (gui_is_dragging()) {
			in_from->accessibility_drop();
		} else {
			in_from->accessibility_drag();
		}
	}

	const struct {
		StringName action;
		Side side;
	} directions[] = {
		{ CACHED_NAME("ui_up"), SIDE_TOP },
		{ CACHED_NAME("ui_left"), SIDE_LEFT },
		{ CACHED_NAME("ui_right"), SIDE_RIGHT },
		{ CACHED_NAME("ui_down"), SIDE_BOTTOM },
	};
	for (const auto &direction : directions) {
		if (is_fresh_press(in_event, direction.action)) {
			next = in_from->_get_focus_neighbor(direction.side);
			is_navigation = true;
		}
	}

	if (next) {
		play_theme_sound(next->get_theme_sound(CACHED_NAME("focus_sound")));
		next->grab_focus();
		set_input_as_handled();
	} else if (is_navigation && gui.hide_focus && gui.key_focus) {
		// Nowhere to go, so show where the focus already is.
		gui.hide_focus = false;
		gui.key_focus->queue_redraw();
	}
}

// Keys, pad buttons and other actions go to the focused control, then move it.
void Viewport::_gui_handle_action(const Ref<InputEvent> &in_event) {
	if (_try_cancel_with_escape(in_event)) {
		return;
	}
	if (gui.key_focus && !gui.key_focus->is_visible_in_stage()) {
		gui.key_focus->release_focus();
	}
	if (gui.key_focus) {
		if (gui.key_focus->can_run()) {
			gui.key_focus->_call_gui_input(in_event);
		}
		if (is_input_handled()) {
			return;
		}
	}

	Control *from = gui.key_focus ? gui.key_focus : _find_first_root_control();
	if (from && in_event->is_pressed()) {
		_navigate_focus(from, in_event);
	}
}

void Viewport::_gui_input_event(Ref<InputEvent> in_event) {
	RETURN_IF(in_event.is_null());

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		if (button->is_pressed()) {
			_gui_press_mouse(button);
		} else {
			_gui_release_mouse(button);
		}
		return;
	}
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		_gui_handle_motion(motion);
		return;
	}
	if (!_try_deliver_touch_input(in_event) && in_event->is_action_type()) {
		_gui_handle_action(in_event);
	}
}

void Viewport::_perform_drop(Control *in_control) {
	gui_perform_drop_at(in_control ? in_control->get_local_mouse_position() : Vector2(), in_control);
}

void Viewport::_delete_drag_preview() {
	Control *preview = _gui_get_drag_preview();
	if (preview) {
		heap_delete(preview);
		gui.drag_preview_id = ObjectID();
	}
}

// Without a control the drag is only cancelled.
void Viewport::gui_perform_drop_at(const Point2 &in_pos_arg, Control *in_control) {
	gui.drag_successful = in_control && _gui_drop(in_control, in_pos_arg, false);
	_delete_drag_preview();

	Viewport *section_root = get_section_root_viewport();
	section_root->gui.drag_data = Variant();
	section_root->gui.global_dragging = false;
	gui.dragging = false;
	gui.drag_description = String();
	gui.drag_mouse_over = nullptr;
	Viewport::_propagate_drag_notification(section_root, NOTIFICATION_DRAG_END);
	// The cursor shape changes without waiting for the mouse to move.
	update_mouse_cursor_state();
}

// A release handled before the controls saw it still frees its button.
void Viewport::_gui_cleanup_internal_state(Ref<InputEvent> in_event) {
	RETURN_IF(in_event.is_null());

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid() && !button->is_pressed()) {
		gui.mouse_focus_mask.clear_flag(mouse_button_to_mask(button->get_button_index()));
	}
}

List<Control *>::Element *Viewport::_gui_add_root_control(Control *in_control) {
	gui.roots_order_dirty = true;
	return gui.roots.push_back(in_control);
}

void Viewport::gui_set_root_order_dirty() {
	ERR_MAIN_THREAD_GUARD;
	gui.roots_order_dirty = true;
}

void Viewport::_gui_force_drag_start() {
	Viewport *section_root = get_section_root_viewport();
	section_root->gui.global_dragging = true;
}

void Viewport::_gui_force_drag_cancel() {
	Viewport *section_root = get_section_root_viewport();
	section_root->gui.global_dragging = false;
}

void Viewport::_gui_force_drag(Control *in_base, const Variant &in_data_arg, Control *in_control) {
	RETURN_IF_MSG(in_data_arg.get_type() == Variant::NIL, "Drag data must be a value.");

	Viewport *section_root = get_section_root_viewport();
	RETURN_IF(!section_root->gui.global_dragging);

	gui.dragging = true;
	section_root->gui.drag_data = in_data_arg;
	gui.mouse_focus = nullptr;
	gui.mouse_focus_mask.clear();

	if (in_control) {
		_gui_set_drag_preview(in_base, in_control);
	}
	Viewport::_propagate_drag_notification(section_root, NOTIFICATION_DRAG_BEGIN);
}

void Viewport::_gui_set_drag_preview(Control *in_base, Control *in_control) {
	RETURN_IF_NULL(in_control);
	RETURN_IF(in_control->is_inside_stage());
	RETURN_IF(in_control->get_parent() != nullptr);

	_delete_drag_preview();
	in_control->set_as_top_level(true);
	in_control->set_position(gui.last_mouse_pos);
	in_base->get_root_parent_control()->add_child(in_control);
	in_control->move_to_front();

	gui.drag_preview_id = in_control->get_instance_id();
}

Control *Viewport::_gui_get_drag_preview() {
	if (gui.drag_preview_id.is_null()) {
		return nullptr;
	} else {
		Control *drag_preview = ObjectRegistry::get_instance<Control>(gui.drag_preview_id);
		if (!drag_preview) {
			PRINT_ERROR("Don't free the control set as drag preview.");
			gui.drag_preview_id = ObjectID();
		}
		return drag_preview;
	}
}

void Viewport::_gui_remove_root_control(List<Control *>::Element *RI) {
	gui.roots.erase(RI);
}

void Viewport::_gui_unfocus_control(Control *in_control) {
	if (gui.key_focus == in_control) {
		gui.key_focus->release_focus();
	}
}

void Viewport::_forget_hover_of(Control *in_control) {
	const ObjectID id = in_control->get_instance_id();
	if (gui.mouse_over == id || gui.mouse_over_hierarchy.has(id)) {
		_drop_mouse_over(in_control->get_parent_control());
	}
	if (gui.drag_mouse_over == in_control) {
		gui.drag_mouse_over = nullptr;
	}
}

void Viewport::_gui_hide_control(Control *in_control) {
	if (gui.mouse_focus == in_control) {
		_drop_mouse_focus();
	}
	if (gui.key_focus == in_control) {
		gui_release_focus();
	}
	_forget_hover_of(in_control);
	if (gui.tooltip_control == in_control) {
		_gui_cancel_tooltip();
	}
}

// Unlike hiding, this tells the leaving control nothing about button or focus.
void Viewport::_gui_remove_control(Control *in_control) {
	if (gui.mouse_focus == in_control) {
		gui.mouse_focus = nullptr;
		gui.mouse_focus_mask.clear();
	}
	if (gui.key_focus == in_control) {
		gui.key_focus = nullptr;
	}
	_forget_hover_of(in_control);
	if (gui.tooltip_control == in_control) {
		gui.tooltip_control = nullptr;
	}
}

void Viewport::play_theme_sound(const Ref<AudioStream> &in_stream) {
	ERR_MAIN_THREAD_GUARD;
	if (in_stream.is_null() || !get_stage()) {
		return;
	}

	get_stage()->play_theme_sound(in_stream);
}

void Viewport::canvas_item_top_level_changed() {
	_gui_update_mouse_over();
}

static void send_mouse_enter(Control *in_control) {
	in_control->notification(Control::NOTIFICATION_MOUSE_ENTER);
	in_control->emit_signal(SCENE_NAME(mouse_entered));
}

static void send_mouse_exit(Control *in_control) {
	in_control->notification(Control::NOTIFICATION_MOUSE_EXIT);
	in_control->emit_signal(SCENE_NAME(mouse_exited));
}

// How the chain of hovered controls changes when filters or parents change
// under a still mouse. Filled from the hovered control upward.
struct Viewport::HoverChange {
	LocalVector<ObjectID> chain;
	LocalVector<ObjectID> entering;
	LocalVector<int> exiting;
	bool cut = false; // Something below no longer lets hover through.
	bool reached_top = false; // The walk has passed the oldest hovered control.
	bool done = false;

	void stop_chain() {
		if (reached_top) {
			done = true;
		} else {
			cut = true;
		}
	}

	void visit(const Control *in_control, const LocalVector<ObjectID> &in_hovered) {
		const ObjectID id = in_control->get_instance_id();
		const Control::MouseFilter filter = in_control->get_mouse_filter_with_override();
		const bool ignores = filter == Control::MOUSE_FILTER_IGNORE;
		const int found = in_hovered.find(id);
		if (found >= 0 && (cut || ignores)) {
			exiting.push_back(found);
		}
		if (found == 0) {
			if (cut) {
				done = true;
				return;
			}
			reached_top = true;
		}
		if (!cut && !ignores) {
			chain.push_back(id);
			if (found < 0) {
				entering.push_back(id);
			}
		}
		if (filter == Control::MOUSE_FILTER_STOP) {
			stop_chain();
		}
	}
};

void Viewport::_plan_hover_change(CanvasItem *in_over, HoverChange &out_change) const {
	CanvasItem *item = in_over;
	while (item && !out_change.done) {
		const Control *control = Object::cast_to<Control>(item);
		if (control) {
			out_change.visit(control, gui.mouse_over_hierarchy);
		}
		if (!out_change.done && item->is_set_as_top_level()) {
			out_change.stop_chain();
			item = Object::cast_to<CanvasItem>(item->get_parent());
		} else {
			item = item->get_parent_item();
		}
	}
}

void Viewport::_send_hover_change(CanvasItem *in_over, const HoverChange &in_change) {
	gui.sending_mouse_enter_exit_notifications = true;

	// The control under the mouse is the last one in the hovered chain.
	if (in_over && !in_change.exiting.is_empty() && in_change.exiting[0] == (int)gui.mouse_over_hierarchy.size() - 1) {
		in_over->notification(Control::NOTIFICATION_MOUSE_EXIT_SELF);
		gui.mouse_over = ObjectID();
	}
	for (int index : in_change.exiting) {
		Control *control = ObjectRegistry::get_instance<Control>(gui.mouse_over_hierarchy[index]);
		if (control) {
			send_mouse_exit(control);
		}
	}

	// The stored chain runs from the oldest ancestor down.
	const int count = in_change.chain.size();
	gui.mouse_over_hierarchy.resize(count);
	for (int i = 0; i < count; i++) {
		gui.mouse_over_hierarchy[i] = in_change.chain[count - 1 - i];
	}

	for (int i = (int)in_change.entering.size() - 1; i >= 0; i--) {
		Control *control = ObjectRegistry::get_instance<Control>(in_change.entering[i]);
		if (control) {
			send_mouse_enter(control);
		}
	}

	gui.sending_mouse_enter_exit_notifications = false;
}

// Refreshes hover after a filter or the tree changes under a still mouse.
void Viewport::_gui_update_mouse_over() {
	if (gui.mouse_over.is_null() || gui.mouse_over_hierarchy.is_empty()) {
		return;
	}

	if (gui.sending_mouse_enter_exit_notifications) {
		// A callback caused this, so it waits for the next frame.
		const Callable again = member_callable(this, &Viewport::_gui_update_mouse_over);
		if (get_stage() && !get_stage()->is_connected(CACHED_NAME("process_frame"), again)) {
			get_stage()->connect(CACHED_NAME("process_frame"), again, CONNECT_ONE_SHOT);
		}
		return;
	}

	CanvasItem *over = ObjectRegistry::get_instance<CanvasItem>(gui.mouse_over);
	HoverChange change;
	_plan_hover_change(over, change);
	if (!change.exiting.is_empty() || !change.entering.is_empty()) {
		_send_hover_change(over, change);
	}
}

Window *Viewport::get_base_window() {
	ERR_READ_THREAD_GUARD_V(nullptr);
	RETURN_VALUE_IF(!is_inside_stage(), nullptr);

	Viewport *v = this;
	Window *w = Object::cast_to<Window>(v);
	while (!w) {
		v = v->get_parent_viewport();
		w = Object::cast_to<Window>(v);
	}

	return w;
}

void Viewport::_gui_remove_focus_for_window(Entity *in_window_arg) {
	if (get_base_window() == in_window_arg) {
		gui_release_focus();
	}
}

bool Viewport::_gui_control_has_focus(const Control *in_control, bool in_ignore_hidden_focus) {
	return (!in_ignore_hidden_focus || !gui.hide_focus) && gui.key_focus == in_control;
}

void Viewport::_gui_control_grab_focus(Control *in_control, bool in_hide_focus) {
	if (gui.key_focus && gui.key_focus == in_control) {
		// Only worry about the focus visibility change.
		if (in_hide_focus != gui.hide_focus && _can_hide_focus_state()) {
			gui.hide_focus = in_hide_focus;
			in_control->queue_redraw();
		}
		return;
	}

	get_stage()->call_group("_viewports", "_gui_remove_focus_for_window", get_base_window());
	if (in_control->is_inside_stage() && in_control->get_viewport() == this) {
		gui.key_focus = in_control;
		if (_can_hide_focus_state()) {
			gui.hide_focus = in_hide_focus;
		}
		emit_signal(CACHED_NAME("gui_focus_changed"), in_control);
		in_control->notification(Control::NOTIFICATION_FOCUS_ENTER);
		in_control->queue_redraw();
	}
}

void Viewport::_gui_accept_event() {
	if (is_inside_stage()) {
		set_input_as_handled();
	}
}

// A button event the engine makes up to start or end a press on a control.
static Ref<InputEventMouseButton> make_internal_button(int in_bit, const Point2 &in_position, bool in_pressed) {
	Ref<InputEventMouseButton> button;
	button.instantiate();
	button->set_position(in_position);
	button->set_button_index(MouseButton(in_bit + 1));
	button->set_pressed(in_pressed);
	button->set_device(InputEvent::DEVICE_ID_INTERNAL);
	return button;
}

// Ends every held button on the control that has them.
void Viewport::_drop_mouse_focus() {
	Control *control = gui.mouse_focus;
	const BitField<MouseButtonMask> mask = gui.mouse_focus_mask;
	gui.mouse_focus = nullptr;
	gui.mouse_focus_mask.clear();

	if (!control) {
		return;
	}
	// Left, right and middle.
	for (int i = 0; i < 3; i++) {
		if ((int)mask & (1 << i)) {
			const Ref<InputEventMouseButton> release = make_internal_button(i, control->get_local_mouse_position(), false);
			release->set_global_position(control->get_local_mouse_position());
			control->_call_gui_input(release);
		}
	}
}

void Viewport::_drop_physics_mouseover(bool in_paused_only) {
#ifndef PHYSICS_PLANAR_DISABLED
	_cleanup_mouseover_colliders(true, in_paused_only);
#endif // PHYSICS_PLANAR_DISABLED

#ifndef PHYSICS_SPATIAL_DISABLED
	if (physics_object_over.is_valid()) {
		CollisionObject3D *co = ObjectRegistry::get_instance<CollisionObject3D>(physics_object_over);
		if (co) {
			if (!co->is_inside_stage()) {
				physics_object_over = ObjectID();
				physics_object_capture = ObjectID();
			} else if (!(in_paused_only && co->can_run())) {
				co->_mouse_exit();
				physics_object_over = ObjectID();
				physics_object_capture = ObjectID();
			}
		}
	}
#endif // PHYSICS_SPATIAL_DISABLED
}

void Viewport::_gui_grab_click_focus(Control *in_control) {
	gui.mouse_click_grabber = in_control;
	member_callable(this, &Viewport::_post_gui_grab_click_focus).call_deferred();
}

// Moves a held press from one control to the one that asked for it.
void Viewport::_post_gui_grab_click_focus() {
	Control *grabber = gui.mouse_click_grabber;
	// An earlier call has already served the request.
	if (!grabber) {
		return;
	}
	gui.mouse_click_grabber = nullptr;

	if (!gui.mouse_focus || gui.mouse_focus == grabber) {
		return;
	}
	const BitField<MouseButtonMask> mask = gui.mouse_focus_mask;

	const Point2 left_at = gui.mouse_focus->get_global_transform_with_canvas().affine_inverse().xform(gui.last_mouse_pos);
	for (int i = 0; i < 3; i++) {
		if ((int)mask & (1 << i)) {
			gui.mouse_focus->_call_gui_input(make_internal_button(i, left_at, false));
		}
	}

	gui.mouse_focus = grabber;
	const Point2 entered_at = gui.mouse_focus->get_global_transform_with_canvas().affine_inverse().xform(gui.last_mouse_pos);
	for (int i = 0; i < 3; i++) {
		if ((int)mask & (1 << i)) {
			member_callable(gui.mouse_focus, &Control::_call_gui_input).call_deferred(make_internal_button(i, entered_at, true));
		}
	}
}

///////////////////////////////

void Viewport::_push_text_input(const String &in_text, bool in_emit_signal) {
	ERR_MAIN_THREAD_GUARD;
	if (gui.subwindow_focused) {
		gui.subwindow_focused->push_text_input(in_text);
		return;
	}
	if (!gui.key_focus) {
		return;
	}
	gui.key_focus->call(CACHED_NAME("_set_text"), in_text, in_emit_signal);
}

void Viewport::push_text_input(const String &in_text) {
	_push_text_input(in_text, false);
}

// How far a coordinate lies outside a span. Negative before it, positive after.
static int get_distance_past(real_t in_value, int in_start, int in_length) {
	if (in_value < in_start) {
		return int(in_value - in_start);
	}
	if (in_value > in_start + in_length) {
		return int(in_value - (in_start + in_length));
	}
	return 0;
}

Viewport::SubWindowResize Viewport::_sub_window_get_resize_margin(Window *in_subwindow, const Point2 &in_point) {
	if (in_subwindow->get_flag(Window::FLAG_BORDERLESS) || in_subwindow->get_flag(Window::FLAG_RESIZE_DISABLED)) {
		return SUB_WINDOW_RESIZE_DISABLED;
	}

	// The window and its title bar.
	Rect2i rect = Rect2i(in_subwindow->get_position(), in_subwindow->get_size());
	const int title_height = in_subwindow->theme_cache.title_height;
	rect.position.y -= title_height;
	rect.size.y += title_height;
	if (rect.has_point(in_point)) {
		return SUB_WINDOW_RESIZE_DISABLED;
	}

	const int past_x = get_distance_past(in_point.x, rect.position.x, rect.size.x);
	const int past_y = get_distance_past(in_point.y, rect.position.y, rect.size.y);
	const int margin = in_subwindow->theme_cache.resize_margin;
	if (Math::abs(past_x) > margin || Math::abs(past_y) > margin) {
		return SUB_WINDOW_RESIZE_DISABLED;
	}

	// Rows run top to bottom and columns left to right.
	static constexpr SubWindowResize EDGES[3][3] = {
		{ SUB_WINDOW_RESIZE_TOP_LEFT, SUB_WINDOW_RESIZE_TOP, SUB_WINDOW_RESIZE_TOP_RIGHT },
		{ SUB_WINDOW_RESIZE_LEFT, SUB_WINDOW_RESIZE_DISABLED, SUB_WINDOW_RESIZE_RIGHT },
		{ SUB_WINDOW_RESIZE_BOTTOM_LEFT, SUB_WINDOW_RESIZE_BOTTOM, SUB_WINDOW_RESIZE_BOTTOM_RIGHT },
	};
	return EDGES[SIGN(past_y) + 1][SIGN(past_x) + 1];
}

void Viewport::_sub_window_refocus(Window *in_window_arg) {
	if (gui.subwindow_focused != in_window_arg) {
		_sub_window_grab_focus(in_window_arg);
	}
}

void Viewport::_move_dragged_subwindow(const Vector2 &in_mouse) {
	Window *window = gui.currently_dragged_subwindow;
	const Vector2 moved = in_mouse - gui.subwindow_drag_from;
	Rect2i rect(gui.subwindow_drag_pos + moved, window->get_size());
	if (window->is_clamped_to_embedder()) {
		rect = window->fit_rect_in_parent(rect, get_visible_rect());
	}

	window->_rect_changed_callback(rect);

	if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_CURSOR_SHAPE)) {
		DisplaySystem::get_singleton()->cursor_set_shape(DisplaySystemEnums::CURSOR_MOVE);
	}
}

// Moves one pair of edges. A negative pull drags the near edge, a positive one
// the far edge. Neither can shrink the side by more than the slack.
static void pull_edge(int &io_position, int &io_length, int in_moved, int in_slack, int in_pull) {
	if (in_pull < 0) {
		const int step = MIN(in_moved, in_slack);
		io_position += step;
		io_length -= step;
	} else if (in_pull > 0) {
		io_length += MAX(in_moved, -in_slack);
	}
}

void Viewport::_resize_dragged_subwindow(const Vector2 &in_mouse) {
	// Across and down, for each resize edge in the order of the enum.
	static constexpr int PULLS[SUB_WINDOW_RESIZE_MAX][2] = {
		{ 0, 0 },
		{ -1, -1 },
		{ 0, -1 },
		{ 1, -1 },
		{ -1, 0 },
		{ 1, 0 },
		{ -1, 1 },
		{ 0, 1 },
		{ 1, 1 },
	};

	Window *window = gui.currently_dragged_subwindow;
	const Vector2i moved = in_mouse - gui.subwindow_drag_from;
	const Size2i min_size = window->get_min_size();
	const Size2i smallest = Size2i(window->get_clamped_minimum_size()).maxi(1);

	Rect2i rect = gui.subwindow_resize_from_rect;
	const Size2i slack = rect.size - smallest;
	const int *pull = PULLS[gui.subwindow_resize_mode];
	pull_edge(rect.position.x, rect.size.x, moved.x, slack.x, pull[0]);
	pull_edge(rect.position.y, rect.size.y, moved.y, slack.y, pull[1]);

	// A maximum smaller than the minimum is not a maximum.
	const Size2i max_size = window->get_max_size();
	if ((max_size.x > 0 || max_size.y > 0) && max_size.x >= min_size.x && max_size.y >= min_size.y) {
		rect.size = rect.size.min(max_size.maxi(1));
	}

	window->_rect_changed_callback(rect);
}

void Viewport::_finish_subwindow_drag(const Point2 &in_mouse) {
	if (gui.subwindow_drag == SUB_WINDOW_DRAG_CLOSE && gui.subwindow_drag_close_rect.has_point(in_mouse)) {
		gui.currently_dragged_subwindow->_event_callback(DisplaySystemEnums::WINDOW_EVENT_CLOSE_REQUEST);
	}
	gui.subwindow_drag = SUB_WINDOW_DRAG_DISABLED;
	// Closing can erase the window.
	if (gui.currently_dragged_subwindow != nullptr) {
		_sub_window_update(gui.currently_dragged_subwindow);
		gui.currently_dragged_subwindow = nullptr;
	}
}

void Viewport::_continue_subwindow_drag(const Vector2 &in_mouse) {
	switch (gui.subwindow_drag) {
		case SUB_WINDOW_DRAG_MOVE: {
			_move_dragged_subwindow(in_mouse);
		} break;
		case SUB_WINDOW_DRAG_CLOSE: {
			gui.subwindow_drag_close_inside = gui.subwindow_drag_close_rect.has_point(in_mouse);
		} break;
		case SUB_WINDOW_DRAG_RESIZE: {
			_resize_dragged_subwindow(in_mouse);
		} break;
		case SUB_WINDOW_DRAG_DISABLED: {
		} break;
	}

	if (gui.currently_dragged_subwindow) {
		_sub_window_update(gui.currently_dragged_subwindow);
	}
}

// A drag of a window takes every event until the left button comes up.
bool Viewport::_try_drive_subwindow_drag(const Ref<InputEvent> &in_event) {
	RETURN_VALUE_IF_NULL(gui.currently_dragged_subwindow, false);

	if (is_left_button(in_event, false)) {
		const Ref<InputEventMouseButton> button = in_event;
		_finish_subwindow_drag(button->get_position());
	}
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		_continue_subwindow_drag(motion->get_position());
	}
	return true;
}

bool Viewport::_try_press_title_bar(Window *in_window_arg, const Point2 &in_mouse, const Rect2i &in_rect_arg) {
	const auto &theme = in_window_arg->theme_cache;
	const Rect2i title_bar(in_rect_arg.position.x, in_rect_arg.position.y - theme.title_height, in_rect_arg.size.x, theme.title_height);
	if (title_bar.size.y <= 0 || !title_bar.has_point(in_mouse)) {
		return false;
	}

	Rect2 close_rect;
	close_rect.position = Vector2(in_rect_arg.position.x + in_rect_arg.size.x - theme.close_h_offset, in_rect_arg.position.y - theme.close_v_offset);
	close_rect.size = theme.close->get_size();
	_sub_window_refocus(in_window_arg);

	if (close_rect.has_point(in_mouse)) {
		gui.subwindow_drag = SUB_WINDOW_DRAG_CLOSE;
		gui.subwindow_drag_close_inside = true;
		gui.subwindow_drag_close_rect = close_rect;
	} else {
		gui.subwindow_drag = SUB_WINDOW_DRAG_MOVE;
	}
	gui.subwindow_drag_from = in_mouse;
	gui.subwindow_drag_pos = in_window_arg->get_position();
	_sub_window_update(in_window_arg);
	return true;
}

bool Viewport::_try_press_resize_edge(Window *in_window_arg, const Point2 &in_mouse, const Rect2i &in_rect_arg) {
	gui.subwindow_resize_mode = _sub_window_get_resize_margin(in_window_arg, in_mouse);
	if (gui.subwindow_resize_mode == SUB_WINDOW_RESIZE_DISABLED) {
		return false;
	}
	_sub_window_refocus(in_window_arg);
	gui.subwindow_resize_from_rect = in_rect_arg;
	gui.subwindow_drag_from = in_mouse;
	gui.subwindow_drag = SUB_WINDOW_DRAG_RESIZE;
	return true;
}

// Starts whatever a left press on this window starts. Returns false when the
// press is not on it.
bool Viewport::_try_press_subwindow(Window *in_window_arg, const Point2 &in_mouse) {
	const Rect2i rect = Rect2i(in_window_arg->get_position(), in_window_arg->get_size());
	if (!in_window_arg->get_flag(Window::FLAG_BORDERLESS)) {
		if (_try_press_title_bar(in_window_arg, in_mouse, rect) || _try_press_resize_edge(in_window_arg, in_mouse, rect)) {
			return true;
		}
	}
	if (!rect.has_point(in_mouse)) {
		return false;
	}
	_sub_window_refocus(in_window_arg);
	return true;
}

// A left press picks the front window under it, or takes focus off all of them.
void Viewport::_sub_window_handle_press(const Ref<InputEvent> &in_event) {
	if (!is_left_button(in_event, true)) {
		return;
	}
	const Ref<InputEventMouseButton> button = in_event;

	Window *pressed = nullptr;
	for (int i = gui.sub_windows.size() - 1; i >= 0 && !pressed; i--) {
		Window *window = gui.sub_windows[i].window;
		if (_try_press_subwindow(window, button->get_position())) {
			pressed = window;
		}
	}
	gui.currently_dragged_subwindow = pressed;

	if (!pressed && gui.subwindow_focused) {
		_sub_window_grab_focus(nullptr);
	}
}

// Keeps the motion near an edge of the focused window, to show what it resizes.
bool Viewport::_try_show_resize_cursor(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseMotion> motion = in_event;
	if (!gui.subwindow_focused || motion.is_null()) {
		return false;
	}
	const SubWindowResize edge = _sub_window_get_resize_margin(gui.subwindow_focused, motion->get_position());
	if (edge == SUB_WINDOW_RESIZE_DISABLED) {
		return false;
	}

	static constexpr DisplaySystemEnums::CursorShape SHAPES[SUB_WINDOW_RESIZE_MAX] = {
		DisplaySystemEnums::CURSOR_ARROW,
		DisplaySystemEnums::CURSOR_FDIAGSIZE,
		DisplaySystemEnums::CURSOR_VSIZE,
		DisplaySystemEnums::CURSOR_BDIAGSIZE,
		DisplaySystemEnums::CURSOR_HSIZE,
		DisplaySystemEnums::CURSOR_HSIZE,
		DisplaySystemEnums::CURSOR_BDIAGSIZE,
		DisplaySystemEnums::CURSOR_VSIZE,
		DisplaySystemEnums::CURSOR_FDIAGSIZE
	};
	if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_CURSOR_SHAPE)) {
		DisplaySystem::get_singleton()->cursor_set_shape(SHAPES[edge]);
	}
	return true;
}

void Viewport::_sub_window_send_input(Window *in_window_arg, const Ref<InputEvent> &in_event) {
	Transform2D to_window;
	to_window.set_origin(-in_window_arg->get_position());
	in_window_arg->_window_input(in_event->xformed_by(to_window));
}

// Windows that never take focus still get the mouse events over them.
bool Viewport::_try_send_to_unfocusable_subwindow(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouse> mouse = in_event;
	if (mouse.is_null()) {
		return false;
	}
	for (int i = gui.sub_windows.size() - 1; i >= 0; i--) {
		Window *window = gui.sub_windows[i].window;
		if (!window->get_flag(Window::FLAG_NO_FOCUS) || window->get_flag(Window::FLAG_MOUSE_PASSTHROUGH)) {
			continue;
		}
		if (Rect2i(window->get_position(), window->get_size()).has_point(mouse->get_position())) {
			_sub_window_send_input(window, in_event);
			return true;
		}
	}
	return false;
}

// Returns whether an embedded window used the event.
bool Viewport::_sub_windows_forward_input(const Ref<InputEvent> &in_event) {
	if (gui.subwindow_drag != SUB_WINDOW_DRAG_DISABLED) {
		return _try_drive_subwindow_drag(in_event);
	}

	_sub_window_handle_press(in_event);
	if (_try_show_resize_cursor(in_event)) {
		return true;
	}
	// The press has just started a drag.
	if (gui.subwindow_drag != SUB_WINDOW_DRAG_DISABLED) {
		return true;
	}

	if (!gui.subwindow_focused) {
		return _try_send_to_unfocusable_subwindow(in_event);
	}
	_sub_window_send_input(gui.subwindow_focused, in_event);
	return true;
}

void Viewport::_window_start_drag(Window *in_window_arg) {
	RETURN_IF(_sub_window_find(in_window_arg) == -1);

	_sub_window_refocus(in_window_arg);
	gui.subwindow_drag = SUB_WINDOW_DRAG_MOVE;
	gui.subwindow_drag_from = get_mouse_position();
	gui.subwindow_drag_pos = in_window_arg->get_position();
	gui.currently_dragged_subwindow = in_window_arg;
	_sub_window_update(in_window_arg);
}

void Viewport::_window_start_resize(SubWindowResize in_edge, Window *in_window_arg) {
	RETURN_IF(_sub_window_find(in_window_arg) == -1);
	const Rect2i rect = Rect2i(in_window_arg->get_position(), in_window_arg->get_size());

	_sub_window_refocus(in_window_arg);
	gui.subwindow_drag = SUB_WINDOW_DRAG_RESIZE;
	gui.subwindow_resize_mode = in_edge;
	gui.subwindow_resize_from_rect = rect;
	gui.subwindow_drag_from = get_mouse_position();
	gui.subwindow_drag_pos = in_window_arg->get_position();
	gui.currently_dragged_subwindow = in_window_arg;
	_sub_window_update(in_window_arg);
}

// Finds the hovered control in every viewport and sends the enter and exit
// notifications that follow.
void Viewport::_update_mouse_over(const Ref<InputEventMouse> &in_mm_arg) {
	// A viewport inside a container is updated by the viewport around it.
	if (is_attached_in_viewport()) {
		return;
	}

	Window *root = get_stage()->get_root();
	if (root->is_embedding_subwindows() || is_sub_viewport()) {
		_update_mouse_over(in_mm_arg->get_position());
		return;
	}

	// With native windows the display system knows where the mouse is.
	Window *receiver = root->gui.windowmanager_window_over;
	if (!receiver) {
		return;
	}
	Vector2 position = in_mm_arg->get_position();
	if (receiver->get_window_id() != in_mm_arg->get_window_id()) {
		position = DisplaySystem::get_singleton()->mouse_get_position() - receiver->get_position();
		position = receiver->get_final_transform().affine_inverse().xform(position);
	}
	receiver->_update_mouse_over(position);
}

void Viewport::_leave_subwindow_over() {
	if (gui.subwindow_over) {
		gui.subwindow_over->_mouse_leave_viewport();
		gui.subwindow_over = nullptr;
	}
}

// The front embedded window whose content or border covers the point.
Window *Viewport::_find_subwindow_at(const Point2 &in_point) const {
	for (int i = gui.sub_windows.size() - 1; i >= 0; i--) {
		Window *window = gui.sub_windows[i].window;
		Rect2 rect = Rect2(window->get_position(), window->get_size());
		if (!window->get_flag(Window::FLAG_BORDERLESS)) {
			const int title_height = window->theme_cache.title_height;
			const int margin = window->theme_cache.resize_margin;
			rect.position -= Vector2(margin, title_height + margin);
			rect.size += Vector2(margin * 2, title_height + margin * 2);
		}
		if (rect.has_point(in_point)) {
			return window;
		}
	}
	return nullptr;
}

// Nothing below an embedded window is hovered while the mouse is on it.
void Viewport::_hover_subwindow(Window *in_window_arg, const Point2 &in_point) {
	const bool on_content = Rect2(in_window_arg->get_position(), in_window_arg->get_size()).has_point(in_point);
	if (gui.mouse_over.is_valid()) {
		_drop_mouse_over();
	} else if (!gui.subwindow_over) {
		_drop_physics_mouseover();
	}

	if (!on_content) {
		_leave_subwindow_over();
		return;
	}
	if (in_window_arg != gui.subwindow_over) {
		_leave_subwindow_over();
		gui.subwindow_over = in_window_arg;
	}
	if (!in_window_arg->is_input_disabled()) {
		in_window_arg->_update_mouse_over(in_window_arg->get_final_transform().affine_inverse().xform(in_point - in_window_arg->get_position()));
	}
}

// Collects the controls hover newly reaches, from the one under the mouse up.
// Returns the first ancestor that is hovered already.
Control *Viewport::_collect_hover_chain(Control *in_over, LocalVector<ObjectID> &out_entering) const {
	for (CanvasItem *item = in_over; item; item = item->get_parent_item()) {
		Control *control = Object::cast_to<Control>(item);
		// Anything but a control lets hover pass.
		const Control::MouseFilter filter = control ? control->get_mouse_filter_with_override() : Control::MOUSE_FILTER_PASS;
		if (control && filter != Control::MOUSE_FILTER_IGNORE) {
			const int found = gui.mouse_over_hierarchy.find(control->get_instance_id());
			if (found >= 0) {
				return ObjectRegistry::get_instance<Control>(gui.mouse_over_hierarchy[found]);
			}
			out_entering.push_back(control->get_instance_id());
		}
		if (filter == Control::MOUSE_FILTER_STOP || item->is_set_as_top_level()) {
			return nullptr;
		}
	}
	return nullptr;
}

void Viewport::_enter_hover(const ObjectID &in_over, const LocalVector<ObjectID> &in_entering) {
	gui.mouse_over = in_over;
	gui.mouse_over_hierarchy.reserve(gui.mouse_over_hierarchy.size() + in_entering.size());

	gui.sending_mouse_enter_exit_notifications = true;
	// Parents hear first.
	for (int i = (int)in_entering.size() - 1; i >= 0; i--) {
		Control *control = ObjectRegistry::get_instance<Control>(in_entering[i]);
		if (control) {
			gui.mouse_over_hierarchy.push_back(in_entering[i]);
			send_mouse_enter(control);
		}
	}
	CanvasItem *item = ObjectRegistry::get_instance<CanvasItem>(gui.mouse_over);
	if (item) {
		item->notification(Control::NOTIFICATION_MOUSE_ENTER_SELF);
	}
	gui.sending_mouse_enter_exit_notifications = false;
}

// Returns whether the mouse has reached a new control.
bool Viewport::_try_move_hover(Control *in_over) {
	const ObjectID over_id = in_over ? in_over->get_instance_id() : ObjectID();
	if (over_id == gui.mouse_over && (in_over || gui.mouse_over_hierarchy.is_empty())) {
		return false;
	}

	Control *common = nullptr;
	LocalVector<ObjectID> entering;
	if (in_over) {
		common = _collect_hover_chain(in_over, entering);
	}
	if (gui.mouse_over.is_valid() || !gui.mouse_over_hierarchy.is_empty()) {
		_drop_mouse_over(common);
	} else {
		_drop_physics_mouseover();
	}

	if (!in_over) {
		return false;
	}
	_enter_hover(over_id, entering);
	return true;
}

void Viewport::_update_mouse_over_inside(SubViewportContainer *in_container, const Point2 &in_point, bool in_entered) {
	Vector2 local = in_container->get_global_transform_with_canvas().affine_inverse().xform(in_point);
	if (in_container->is_stretch_enabled()) {
		local /= in_container->get_stretch_shrink();
	}

	for (int i = 0; i < in_container->get_child_count(); i++) {
		SubViewport *view = Object::cast_to<SubViewport>(in_container->get_child(i));
		if (!view || view->is_input_disabled()) {
			continue;
		}
		if (in_entered) {
			view->notification(NOTIFICATION_VP_MOUSE_ENTER);
		}
		view->_update_mouse_over(view->get_final_transform().affine_inverse().xform(local));
	}
}

void Viewport::_update_mouse_over(Vector2 in_pos_arg) {
	// Kept here because the event itself may never reach this viewport.
	gui.last_mouse_pos = in_pos_arg;

	if (is_embedding_subwindows()) {
		Window *covering = _find_subwindow_at(in_pos_arg);
		if (covering) {
			_hover_subwindow(covering, in_pos_arg);
			return;
		}
		_leave_subwindow_over();
	}

	Control *over = gui_find_control(in_pos_arg);
	get_section_root_viewport()->gui.target_control = over;
	const bool entered = _try_move_hover(over);

	SubViewportContainer *container = Object::cast_to<SubViewportContainer>(over);
	if (!container) {
		return;
	}
	_update_mouse_over_inside(container, in_pos_arg, entered);

	// Set after the inner viewports, or picking inside them would not work.
	Viewport *section_root = get_section_root_viewport();
	if (section_root && container->is_mouse_target_enabled()) {
		section_root->gui.target_control = over;
	}
}

void Viewport::_mouse_leave_viewport() {
	if (!is_inside_stage() || is_input_disabled()) {
		return;
	}
	if (gui.subwindow_over) {
		_leave_subwindow_over();
	} else if (gui.mouse_over.is_valid()) {
		_drop_mouse_over();
	}
	notification(NOTIFICATION_VP_MOUSE_EXIT);
}

void Viewport::_leave_inner_viewports(const SubViewportContainer *in_container) {
	if (!in_container) {
		return;
	}
	for (int i = 0; i < in_container->get_child_count(); i++) {
		SubViewport *view = Object::cast_to<SubViewport>(in_container->get_child(i));
		if (view) {
			view->_mouse_leave_viewport();
		}
	}
}

// Sends exits from the newest hovered control up to the one to keep.
void Viewport::_exit_hover_above(const Control *in_until_control) {
	const int kept = in_until_control ? gui.mouse_over_hierarchy.find(in_until_control->get_instance_id()) + 1 : 0;
	for (int i = gui.mouse_over_hierarchy.size() - 1; i >= kept; i--) {
		Control *control = ObjectRegistry::get_instance<Control>(gui.mouse_over_hierarchy[i]);
		if (control && control->is_inside_stage()) {
			send_mouse_exit(control);
		}
	}
	gui.mouse_over_hierarchy.resize(kept);
}

// Ends hover up to, and not including, the given control.
void Viewport::_drop_mouse_over(Control *in_until_control) {
	if (gui.sending_mouse_enter_exit_notifications) {
		member_callable(this, &Viewport::_drop_mouse_over).call_deferred(in_until_control);
		return;
	}

	_gui_cancel_tooltip();
	_leave_inner_viewports(ObjectRegistry::get_instance<SubViewportContainer>(gui.mouse_over));

	gui.sending_mouse_enter_exit_notifications = true;
	CanvasItem *over = ObjectRegistry::get_instance<CanvasItem>(gui.mouse_over);
	if (over && over->is_inside_stage()) {
		over->notification(Control::NOTIFICATION_MOUSE_EXIT_SELF);
	}
	Viewport *section_root = get_section_root_viewport();
	if (section_root && section_root->gui.target_control == over) {
		section_root->gui.target_control = nullptr;
	}
	gui.mouse_over = ObjectID();

	_exit_hover_above(in_until_control);
	gui.sending_mouse_enter_exit_notifications = false;
}

// The editor shows a scene without letting it react to input.
static bool is_in_edited_scene(const Viewport *in_viewport) {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return false;
	}
	const Entity *edited = in_viewport->get_stage()->get_edited_scene_root();
	return edited && edited->is_ancestor_of(in_viewport);
}

// Order is scene input, then controls, then unhandled input.
void Viewport::push_input(RequiredParam<InputEvent> in_event, bool in_local_coords_arg) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!is_inside_stage());
	EXTRACT_PARAM_OR_FAIL(event, in_event);

	if (disable_input || disable_input_override || is_in_edited_scene(this)) {
		return;
	}
	_reset_input_handled();

	const Ref<InputEvent> local = in_local_coords_arg ? Ref<InputEvent>(event) : _make_input_local(event);
	const Ref<InputEventMouse> mouse = local;
	if (mouse.is_valid()) {
		_update_mouse_over(mouse);
	}
	if (is_embedding_subwindows() && _sub_windows_forward_input(local)) {
		set_input_as_handled();
		return;
	}
	if (!_can_consume_input_events()) {
		return;
	}

	if (!is_input_handled()) {
		RETURN_IF(!is_inside_stage());
		get_stage()->_call_input_pause(input_group, Stage::CALL_INPUT_TYPE_INPUT, local, this);
	}
	if (!is_input_handled()) {
		RETURN_IF(!is_inside_stage());
		_gui_input_event(local);
	} else {
		_gui_cleanup_internal_state(local);
	}
	if (!is_input_handled()) {
		_push_unhandled_input_internal(local);
	}
	event_count++;
}

static bool can_be_shortcut(const Ref<InputEvent> &in_event) {
	return Object::cast_to<InputEventKey>(*in_event) || Object::cast_to<InputEventShortcut>(*in_event) || Object::cast_to<InputEventJoypadButton>(*in_event);
}

// The viewport that also gets a shortcut nobody here used, or null.
Viewport *Viewport::_get_shortcut_parent(const Ref<InputEvent> &in_event) const {
	// An event with no window goes to every window. The parent has seen it.
	const Ref<InputEventFromWindow> from_window = in_event;
	if (from_window.is_null() || from_window->get_window_id() == DisplaySystemEnums::INVALID_WINDOW_ID) {
		return nullptr;
	}

	Viewport *above = get_parent_viewport();
	if (!above || above->disable_input || above->disable_input_override || is_in_edited_scene(above)) {
		return nullptr;
	}
	if (!above->handle_input_locally || above->is_embedding_subwindows()) {
		return nullptr;
	}
	return above->_can_consume_input_events() ? above : nullptr;
}

void Viewport::_push_shortcut_input_internal(const Ref<InputEvent> &in_event) {
	if (!can_be_shortcut(in_event)) {
		return;
	}
	RETURN_IF(!is_inside_stage());
	get_stage()->_call_input_pause(shortcut_input_group, Stage::CALL_INPUT_TYPE_SHORTCUT_INPUT, in_event, this);

	if (!propagate_shortcuts_to_parent || is_input_handled()) {
		return;
	}
	Viewport *above = _get_shortcut_parent(in_event);
	if (!above) {
		return;
	}

	above->local_input_handled = false;
	above->shortcut_use_focus_owner = false;
	above->_push_shortcut_input_internal(in_event);
	above->shortcut_use_focus_owner = true;
	if (above->is_input_handled()) {
		set_input_as_handled();
	}
}

void Viewport::_push_unhandled_input_internal(const Ref<InputEvent> &in_event) {
	_push_shortcut_input_internal(in_event);

	// Scripts that only care about keys listen here, and are spared the motion.
	if (!is_input_handled() && Object::cast_to<InputEventKey>(*in_event)) {
		RETURN_IF(!is_inside_stage());
		get_stage()->_call_input_pause(unhandled_key_input_group, Stage::CALL_INPUT_TYPE_UNHANDLED_KEY_INPUT, in_event, this);
	}
	if (!is_input_handled()) {
		RETURN_IF(!is_inside_stage());
		get_stage()->_call_input_pause(unhandled_input_group, Stage::CALL_INPUT_TYPE_UNHANDLED_INPUT, in_event, this);
	}

#if !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)
	// What is left is matched against physics objects on the next physics step.
	if (physics_object_picking && !is_input_handled() && Input::get_singleton()->get_mouse_mode() != Input::MouseMode::MOUSE_MODE_CAPTURED && is_pointer_input(in_event)) {
		physics_picking_events.push_back(in_event);
		set_input_as_handled();
	}
#endif // !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)
}

void Viewport::notify_mouse_entered() {
	if (gui.mouse_in_viewport) {
		PRINT_EDITOR_WARNING("The Viewport was previously notified that the mouse is in its area. There is no need to notify it at this time.");
		return;
	}
	notification(NOTIFICATION_VP_MOUSE_ENTER);
}

void Viewport::notify_mouse_exited() {
	if (!gui.mouse_in_viewport) {
		PRINT_EDITOR_WARNING("The Viewport was previously notified that the mouse has left its area. There is no need to notify it at this time.");
		return;
	}
	_mouse_leave_viewport();
}

#if !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)
void Viewport::set_physics_object_picking(bool in_enable) {
	ERR_MAIN_THREAD_GUARD;
	physics_object_picking = in_enable;
	if (physics_object_picking) {
		add_to_group("_picking_viewports");
	} else {
		physics_picking_events.clear();
		if (is_in_group("_picking_viewports")) {
			remove_from_group("_picking_viewports");
		}
	}
}

bool Viewport::get_physics_object_picking() {
	ERR_READ_THREAD_GUARD_V(false);
	return physics_object_picking;
}

void Viewport::set_physics_object_picking_sort(bool in_enable) {
	ERR_MAIN_THREAD_GUARD;
	physics_object_picking_sort = in_enable;
}

bool Viewport::get_physics_object_picking_sort() {
	ERR_READ_THREAD_GUARD_V(false);
	return physics_object_picking_sort;
}

void Viewport::set_physics_object_picking_first_only(bool in_enable) {
	physics_object_picking_first_only = in_enable;
}

bool Viewport::get_physics_object_picking_first_only() {
	return physics_object_picking_first_only;
}
#endif // !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)

Vector2 Viewport::get_camera_coords(const Vector2 &in_viewport_coords) const {
	ERR_READ_THREAD_GUARD_V(Vector2());
	Transform2D xf = stretch_transform * global_canvas_transform;
	return xf.xform(in_viewport_coords);
}

Vector2 Viewport::get_camera_rect_size() const {
	ERR_READ_THREAD_GUARD_V(Vector2());
	return size;
}

void Viewport::set_disable_input(bool in_disable) {
	ERR_MAIN_THREAD_GUARD;
	if (in_disable == disable_input) {
		return;
	}
	if (in_disable && !disable_input_override) {
		_drop_mouse_focus();
		_mouse_leave_viewport();
		_gui_cancel_tooltip();
	}
	disable_input = in_disable;
}

bool Viewport::is_input_disabled() const {
	ERR_READ_THREAD_GUARD_V(false);
	return disable_input;
}

void Viewport::set_disable_input_override(bool in_disable) {
	ERR_MAIN_THREAD_GUARD;
	if (in_disable == disable_input_override) {
		return;
	}
	if (in_disable && !disable_input) {
		_drop_mouse_focus();
		_mouse_leave_viewport();
		_gui_cancel_tooltip();
	}
	disable_input_override = in_disable;
}

String Viewport::gui_get_drag_description() const {
	ERR_READ_THREAD_GUARD_V(String());
	if (get_section_root_viewport()->gui.drag_description.is_empty()) {
		return RTR("Drag-and-drop data");
	} else {
		return get_section_root_viewport()->gui.drag_description;
	}
}

void Viewport::gui_set_drag_description(const String &in_description) {
	gui.drag_description = in_description;
}

Variant Viewport::gui_get_drag_data() const {
	ERR_READ_THREAD_GUARD_V(Variant());
	return get_section_root_viewport()->gui.drag_data;
}

PackedStringArray Viewport::get_configuration_warnings() const {
	ERR_MAIN_THREAD_GUARD_V(PackedStringArray());
	PackedStringArray warnings = Entity::get_configuration_warnings();

	if (size.x <= 1 || size.y <= 1) {
		warnings.push_back(RTR("The Viewport size must be greater than or equal to 2 pixels on both dimensions to render anything."));
	}
	return warnings;
}

void Viewport::gui_reset_canvas_sort_index() {
	ERR_MAIN_THREAD_GUARD;
	gui.canvas_sort_index = 0;
}

int Viewport::gui_get_canvas_sort_index() {
	ERR_MAIN_THREAD_GUARD_V(0);
	return gui.canvas_sort_index++;
}

void Viewport::gui_release_focus() {
	ERR_MAIN_THREAD_GUARD;
	Control *focused = gui.key_focus;
	if (!focused) {
		return;
	}
	gui.key_focus = nullptr;
	focused->notification(Control::NOTIFICATION_FOCUS_EXIT, true);
	focused->queue_redraw();
}

Control *Viewport::gui_get_focus_owner() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	return gui.key_focus;
}

Control *Viewport::gui_get_hovered_control() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	return ObjectRegistry::get_instance<Control>(gui.mouse_over);
}

void Viewport::set_msaa_2d(MSAA in_msaa) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX(in_msaa, MSAA_MAX);
	if (msaa_2d == in_msaa) {
		return;
	}
	msaa_2d = in_msaa;
	RS::get_singleton()->viewport_set_msaa_2d(viewport, RenderingSystemEnums::ViewportMSAA(in_msaa));
}

Viewport::MSAA Viewport::get_msaa_2d() const {
	ERR_READ_THREAD_GUARD_V(MSAA_DISABLED);
	return msaa_2d;
}

void Viewport::set_msaa_3d(MSAA in_msaa) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX(in_msaa, MSAA_MAX);
	if (msaa_3d == in_msaa) {
		return;
	}
	msaa_3d = in_msaa;
	RS::get_singleton()->viewport_set_msaa_3d(viewport, RenderingSystemEnums::ViewportMSAA(in_msaa));
}

Viewport::MSAA Viewport::get_msaa_3d() const {
	ERR_READ_THREAD_GUARD_V(MSAA_DISABLED);
	return msaa_3d;
}

void Viewport::set_screen_space_aa(ScreenSpaceAA in_screen_space_aa) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX(in_screen_space_aa, SCREEN_SPACE_AA_MAX);
	if (screen_space_aa == in_screen_space_aa) {
		return;
	}
	screen_space_aa = in_screen_space_aa;
	RS::get_singleton()->viewport_set_screen_space_aa(viewport, RenderingSystemEnums::ViewportScreenSpaceAA(in_screen_space_aa));
}

Viewport::ScreenSpaceAA Viewport::get_screen_space_aa() const {
	ERR_READ_THREAD_GUARD_V(SCREEN_SPACE_AA_DISABLED);
	return screen_space_aa;
}

void Viewport::set_use_taa(bool in_use_taa) {
	ERR_MAIN_THREAD_GUARD;
	if (use_taa == in_use_taa) {
		return;
	}
	use_taa = in_use_taa;
	RS::get_singleton()->viewport_set_use_taa(viewport, in_use_taa);
}

bool Viewport::is_using_taa() const {
	ERR_READ_THREAD_GUARD_V(false);
	return use_taa;
}

void Viewport::set_use_debanding(bool in_use_debanding) {
	ERR_MAIN_THREAD_GUARD;
	if (use_debanding == in_use_debanding) {
		return;
	}
	use_debanding = in_use_debanding;
	RS::get_singleton()->viewport_set_use_debanding(viewport, in_use_debanding);
}

bool Viewport::is_using_debanding() const {
	ERR_READ_THREAD_GUARD_V(false);
	return use_debanding;
}

void Viewport::set_mesh_lod_threshold(float in_pixels) {
	ERR_MAIN_THREAD_GUARD;
	mesh_lod_threshold = in_pixels;
	RS::get_singleton()->viewport_set_mesh_lod_threshold(viewport, mesh_lod_threshold);
}

float Viewport::get_mesh_lod_threshold() const {
	ERR_READ_THREAD_GUARD_V(0);
	return mesh_lod_threshold;
}

void Viewport::set_use_occlusion_culling(bool in_use_occlusion_culling) {
	ERR_MAIN_THREAD_GUARD;
	if (use_occlusion_culling == in_use_occlusion_culling) {
		return;
	}

	use_occlusion_culling = in_use_occlusion_culling;
	RS::get_singleton()->viewport_set_use_occlusion_culling(viewport, in_use_occlusion_culling);

	notify_property_list_changed();
}

bool Viewport::is_using_occlusion_culling() const {
	ERR_READ_THREAD_GUARD_V(false);
	return use_occlusion_culling;
}

void Viewport::set_debug_draw(DebugDraw in_debug_draw) {
	ERR_MAIN_THREAD_GUARD;
	debug_draw = in_debug_draw;
	RS::get_singleton()->viewport_set_debug_draw(viewport, RenderingSystemEnums::ViewportDebugDraw(in_debug_draw));
}

Viewport::DebugDraw Viewport::get_debug_draw() const {
	ERR_READ_THREAD_GUARD_V(DEBUG_DRAW_DISABLED);
	return debug_draw;
}

int Viewport::get_render_info(RenderInfoType in_type_arg, RenderInfo in_info) {
	ERR_READ_THREAD_GUARD_V(0);
	return RS::get_singleton()->viewport_get_render_info(viewport, RenderingSystemEnums::ViewportRenderInfoType(in_type_arg), RenderingSystemEnums::ViewportRenderInfo(in_info));
}

void Viewport::set_snap_controls_to_pixels(bool in_enable) {
	ERR_MAIN_THREAD_GUARD;
	snap_controls_to_pixels = in_enable;
}

bool Viewport::is_snap_controls_to_pixels_enabled() const {
	ERR_READ_THREAD_GUARD_V(false);
	return snap_controls_to_pixels;
}

void Viewport::set_snap_2d_transforms_to_pixel(bool in_enable) {
	ERR_MAIN_THREAD_GUARD;
	snap_2d_transforms_to_pixel = in_enable;
	RS::get_singleton()->viewport_set_snap_2d_transforms_to_pixel(viewport, snap_2d_transforms_to_pixel);
}

bool Viewport::is_snap_2d_transforms_to_pixel_enabled() const {
	ERR_READ_THREAD_GUARD_V(false);
	return snap_2d_transforms_to_pixel;
}

void Viewport::set_snap_2d_vertices_to_pixel(bool in_enable) {
	ERR_MAIN_THREAD_GUARD;
	snap_2d_vertices_to_pixel = in_enable;
	RS::get_singleton()->viewport_set_snap_2d_vertices_to_pixel(viewport, snap_2d_vertices_to_pixel);
}

bool Viewport::is_snap_2d_vertices_to_pixel_enabled() const {
	ERR_READ_THREAD_GUARD_V(false);
	return snap_2d_vertices_to_pixel;
}

bool Viewport::gui_is_dragging() const {
	ERR_READ_THREAD_GUARD_V(false);
	return get_section_root_viewport()->gui.global_dragging;
}

bool Viewport::gui_is_drag_successful() const {
	ERR_READ_THREAD_GUARD_V(false);
	return gui.drag_successful;
}

void Viewport::gui_cancel_drag() {
	ERR_MAIN_THREAD_GUARD;
	if (gui_is_dragging()) {
		_perform_drop();
	}
}

void Viewport::set_input_as_handled() {
	ERR_MAIN_THREAD_GUARD;
	if (!handle_input_locally) {
		RETURN_IF(!is_inside_stage());
		Viewport *window_viewport = find_window_viewport(this);
		if (window_viewport != this) {
			window_viewport->set_input_as_handled();
			return;
		}
	}
	local_input_handled = true;
}

bool Viewport::is_input_handled() const {
	ERR_READ_THREAD_GUARD_V(false);
	if (!handle_input_locally) {
		RETURN_VALUE_IF(!is_inside_stage(), false);
		const Viewport *window_viewport = find_window_viewport(const_cast<Viewport *>(this));
		if (window_viewport != this) {
			return window_viewport->is_input_handled();
		}
	}
	return local_input_handled;
}

void Viewport::set_handle_input_locally(bool in_enable) {
	ERR_MAIN_THREAD_GUARD;
	handle_input_locally = in_enable;
}

bool Viewport::is_handling_input_locally() const {
	ERR_READ_THREAD_GUARD_V(false);
	return handle_input_locally;
}

void Viewport::set_propagate_shortcuts_to_parent(bool in_enable) {
	ERR_MAIN_THREAD_GUARD;
	propagate_shortcuts_to_parent = in_enable;
}

bool Viewport::gui_shortcut_use_focus_owner() const {
	ERR_READ_THREAD_GUARD_V(false);
	return shortcut_use_focus_owner;
}

void Viewport::_refresh_texture_filter_cache() const {
	if (!is_inside_stage()) {
		return;
	}

	switch (default_canvas_item_texture_filter) {
		case DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_NEAREST: {
			default_canvas_item_texture_filter_cache = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST;
		} break;
		case DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_LINEAR: {
			default_canvas_item_texture_filter_cache = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR;
		} break;
		case DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS: {
			default_canvas_item_texture_filter_cache = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS;
		} break;
		case DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS: {
			default_canvas_item_texture_filter_cache = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS;
		} break;
		case DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_PARENT_NODE: {
			Entity *p = get_parent();
			CanvasItem *parent_ci = Object::cast_to<CanvasItem>(p);
			if (parent_ci) {
				default_canvas_item_texture_filter_cache = (RenderingSystemEnums::CanvasItemTextureFilter)parent_ci->get_texture_filter_in_tree();
				if (default_canvas_item_texture_filter_cache == RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_DEFAULT) {
					default_canvas_item_texture_filter_cache = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR;
				}
				break;
			}
			Viewport *parent_vp = Object::cast_to<Viewport>(p);
			if (parent_vp) {
				default_canvas_item_texture_filter_cache = (RenderingSystemEnums::CanvasItemTextureFilter)parent_vp->get_texture_filter_in_tree();
				break;
			}
			default_canvas_item_texture_filter_cache = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR;
		} break;
		default: {
		}
	}
}

void Viewport::_update_texture_filter_changed(bool in_propagate) {
	if (!is_inside_stage()) {
		return;
	}
	_refresh_texture_filter_cache();
	RS::get_singleton()->viewport_set_default_canvas_item_texture_filter(viewport, default_canvas_item_texture_filter_cache);
	if (!in_propagate) {
		return;
	}
	// Only children that inherit the filter need to hear of it.
	for (Entity *child : iterate_children()) {
		CanvasItem *item = Object::cast_to<CanvasItem>(child);
		if (item && item->texture_filter == CanvasItem::TEXTURE_FILTER_PARENT_NODE) {
			item->_update_texture_filter_changed(true);
		}
		Viewport *inner = Object::cast_to<Viewport>(child);
		if (inner && inner->default_canvas_item_texture_filter == DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_PARENT_NODE) {
			inner->_update_texture_filter_changed(true);
		}
	}
}

void Viewport::set_default_canvas_item_texture_filter(DefaultCanvasItemTextureFilter in_filter) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX(in_filter, DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_MAX);

	if (default_canvas_item_texture_filter == in_filter) {
		return;
	}
	default_canvas_item_texture_filter = in_filter;
	_update_texture_filter_changed(true);
}

Viewport::DefaultCanvasItemTextureFilter Viewport::get_default_canvas_item_texture_filter() const {
	ERR_READ_THREAD_GUARD_V(DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_NEAREST);
	return default_canvas_item_texture_filter;
}

RenderingSystemEnums::CanvasItemTextureFilter Viewport::get_texture_filter_in_tree() const {
	ERR_READ_THREAD_GUARD_V(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR);
	_refresh_texture_filter_cache();
	return default_canvas_item_texture_filter_cache;
}

void Viewport::_refresh_texture_repeat_cache() const {
	if (!is_inside_stage()) {
		return;
	}

	switch (default_canvas_item_texture_repeat) {
		case DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_DISABLED: {
			default_canvas_item_texture_repeat_cache = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED;
		} break;
		case DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_ENABLED: {
			default_canvas_item_texture_repeat_cache = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_ENABLED;
		} break;
		case DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_MIRROR: {
			default_canvas_item_texture_repeat_cache = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_MIRROR;
		} break;
		case DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_PARENT_NODE: {
			Entity *p = get_parent();
			CanvasItem *parent_ci = Object::cast_to<CanvasItem>(p);
			if (parent_ci) {
				default_canvas_item_texture_repeat_cache = (RenderingSystemEnums::CanvasItemTextureRepeat)parent_ci->get_texture_repeat_in_tree();
				if (default_canvas_item_texture_repeat_cache == RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DEFAULT) {
					default_canvas_item_texture_repeat_cache = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED;
				}
				break;
			}
			Viewport *parent_vp = Object::cast_to<Viewport>(p);
			if (parent_vp) {
				default_canvas_item_texture_repeat_cache = (RenderingSystemEnums::CanvasItemTextureRepeat)parent_vp->get_texture_repeat_in_tree();
				break;
			}
			default_canvas_item_texture_repeat_cache = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED;
		} break;
		default: {
		}
	}
}

void Viewport::_update_texture_repeat_changed(bool in_propagate) {
	if (!is_inside_stage()) {
		return;
	}
	_refresh_texture_repeat_cache();
	RS::get_singleton()->viewport_set_default_canvas_item_texture_repeat(viewport, default_canvas_item_texture_repeat_cache);
	if (!in_propagate) {
		return;
	}
	for (Entity *child : iterate_children()) {
		CanvasItem *item = Object::cast_to<CanvasItem>(child);
		if (item && item->texture_repeat == CanvasItem::TEXTURE_REPEAT_PARENT_NODE) {
			item->_update_texture_repeat_changed(true);
		}
		Viewport *inner = Object::cast_to<Viewport>(child);
		if (inner && inner->default_canvas_item_texture_repeat == DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_PARENT_NODE) {
			inner->_update_texture_repeat_changed(true);
		}
	}
}

void Viewport::set_default_canvas_item_texture_repeat(DefaultCanvasItemTextureRepeat in_repeat) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX(in_repeat, DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_MAX);

	if (default_canvas_item_texture_repeat == in_repeat) {
		return;
	}

	default_canvas_item_texture_repeat = in_repeat;
	_update_texture_repeat_changed(true);
}

Viewport::DefaultCanvasItemTextureRepeat Viewport::get_default_canvas_item_texture_repeat() const {
	ERR_READ_THREAD_GUARD_V(DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	return default_canvas_item_texture_repeat;
}

RenderingSystemEnums::CanvasItemTextureRepeat Viewport::get_texture_repeat_in_tree() const {
	ERR_READ_THREAD_GUARD_V(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	_refresh_texture_repeat_cache();
	return default_canvas_item_texture_repeat_cache;
}

void Viewport::set_vrs_mode(Viewport::VRSMode in_vrs_mode) {
	ERR_MAIN_THREAD_GUARD;
	// Note, set this even if not supported on this hardware, it will only be used if it is but we want to save the value as set by the user.
	vrs_mode = in_vrs_mode;

	switch (in_vrs_mode) {
		case VRS_TEXTURE: {
			RS::get_singleton()->viewport_set_vrs_mode(viewport, RenderingSystemEnums::VIEWPORT_VRS_TEXTURE);
		} break;
		case VRS_XR: {
			RS::get_singleton()->viewport_set_vrs_mode(viewport, RenderingSystemEnums::VIEWPORT_VRS_XR);
		} break;
		default: {
			RS::get_singleton()->viewport_set_vrs_mode(viewport, RenderingSystemEnums::VIEWPORT_VRS_DISABLED);
		} break;
	}

	notify_property_list_changed();
}

Viewport::VRSMode Viewport::get_vrs_mode() const {
	ERR_READ_THREAD_GUARD_V(VRS_DISABLED);
	return vrs_mode;
}

void Viewport::set_vrs_update_mode(VRSUpdateMode in_vrs_update_mode) {
	ERR_MAIN_THREAD_GUARD;

	vrs_update_mode = in_vrs_update_mode;
	switch (in_vrs_update_mode) {
		case VRS_UPDATE_ONCE: {
			RS::get_singleton()->viewport_set_vrs_update_mode(viewport, RenderingSystemEnums::VIEWPORT_VRS_UPDATE_ONCE);
		} break;
		case VRS_UPDATE_ALWAYS: {
			RS::get_singleton()->viewport_set_vrs_update_mode(viewport, RenderingSystemEnums::VIEWPORT_VRS_UPDATE_ALWAYS);
		} break;
		default: {
			RS::get_singleton()->viewport_set_vrs_update_mode(viewport, RenderingSystemEnums::VIEWPORT_VRS_UPDATE_DISABLED);
		} break;
	}
}

Viewport::VRSUpdateMode Viewport::get_vrs_update_mode() const {
	ERR_READ_THREAD_GUARD_V(VRS_UPDATE_DISABLED);
	return vrs_update_mode;
}

void Viewport::set_vrs_texture(Ref<Texture2D> in_texture) {
	ERR_MAIN_THREAD_GUARD;
	vrs_texture = in_texture;

	// The RID is read once here, so a texture that later changes it is not seen.
	RID tex = in_texture.is_valid() ? in_texture->get_rid() : RID();
	RS::get_singleton()->viewport_set_vrs_texture(viewport, tex);
}

Ref<Texture2D> Viewport::get_vrs_texture() const {
	ERR_READ_THREAD_GUARD_V(Ref<Texture2D>());
	return vrs_texture;
}

DisplaySystemEnums::WindowID Viewport::get_window_id() const {
	ERR_READ_THREAD_GUARD_V(DisplaySystemEnums::INVALID_WINDOW_ID);
	return DisplaySystemEnums::MAIN_WINDOW_ID;
}

Viewport *Viewport::get_parent_viewport() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	RETURN_VALUE_IF(!is_inside_stage(), nullptr);
	if (!get_parent()) {
		return nullptr; //root viewport
	}

	return get_parent()->get_viewport();
}

bool Viewport::_embeds_descendant_of(const Entity *in_ancestor) const {
	for (int i = 0; i < gui.sub_windows.size(); i++) {
		if (in_ancestor->is_ancestor_of(gui.sub_windows[i].window)) {
			return true;
		}
	}
	return false;
}

// Whether a window below is shown by a viewport above, or as a native window.
bool Viewport::_has_window_shown_elsewhere() const {
	for (const Viewport *above = this; above->get_parent();) {
		above = above->get_parent()->get_viewport();
		if (above->is_embedding_subwindows() && above->_embeds_descendant_of(this)) {
			return true;
		}
	}
	for (const DisplaySystemEnums::WindowID &id : DisplaySystem::get_singleton()->get_window_list()) {
		const Window *window = Window::get_from_id(id);
		if (window && is_ancestor_of(window)) {
			return true;
		}
	}
	return false;
}

void Viewport::set_embedding_subwindows(bool in_embed) {
	RETURN_IF_WRONG_THREAD;
	if (gui.embed_subwindows_hint == in_embed) {
		return;
	}
	// A window that is already shown would be stranded by the change.
	const bool shown = is_inside_stage() && (gui.embed_subwindows_hint ? !gui.sub_windows.is_empty() : _has_window_shown_elsewhere());
	if (shown) {
		PRINT_WARNING("Can't change \"gui_embed_subwindows\" while a child window is displayed. Consider hiding all child windows before changing this value.");
		return;
	}
	gui.embed_subwindows_hint = in_embed;
}

bool Viewport::is_embedding_subwindows() const {
	ERR_READ_THREAD_GUARD_V(false);
	return gui.embed_subwindows_hint;
}

TypedArray<Window> Viewport::get_embedded_subwindows() const {
	TypedArray<Window> windows;
	for (int i = 0; i < gui.sub_windows.size(); i++) {
		windows.append(gui.sub_windows[i].window);
	}

	return windows;
}

void Viewport::set_drag_threshold(int in_threshold) {
	ERR_MAIN_THREAD_GUARD
	gui.drag_threshold = in_threshold;
}

int Viewport::get_drag_threshold() const {
	ERR_READ_THREAD_GUARD_V(10);
	return gui.drag_threshold;
}

void Viewport::subwindow_set_popup_safe_rect(Window *in_window_arg, const Rect2i &in_rect_arg) {
	int index = _sub_window_find(in_window_arg);
	RETURN_IF(index == -1);

	gui.sub_windows.write[index].parent_safe_rect = in_rect_arg;
}

Rect2i Viewport::subwindow_get_popup_safe_rect(Window *in_window_arg) const {
	int index = _sub_window_find(in_window_arg);
	// FIXME: Re-enable RETURN_IF after rewriting embedded window popup closing.
	// Currently it is expected, that index == -1 can happen.
	if (index == -1) {
		return Rect2i();
	}
	// RETURN_VALUE_IF(index == -1, Rect2i());

	return gui.sub_windows[index].parent_safe_rect;
}

void Viewport::set_sdf_oversize(SDFOversize in_sdf_oversize) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX(in_sdf_oversize, SDF_OVERSIZE_MAX);
	sdf_oversize = in_sdf_oversize;
	RS::get_singleton()->viewport_set_sdf_oversize_and_scale(viewport, RenderingSystemEnums::ViewportSDFOversize(sdf_oversize), RenderingSystemEnums::ViewportSDFScale(sdf_scale));
}

Viewport::SDFOversize Viewport::get_sdf_oversize() const {
	ERR_READ_THREAD_GUARD_V(SDF_OVERSIZE_100_PERCENT);
	return sdf_oversize;
}

void Viewport::set_sdf_scale(SDFScale in_sdf_scale) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX(in_sdf_scale, SDF_SCALE_MAX);
	sdf_scale = in_sdf_scale;
	RS::get_singleton()->viewport_set_sdf_oversize_and_scale(viewport, RenderingSystemEnums::ViewportSDFOversize(sdf_oversize), RenderingSystemEnums::ViewportSDFScale(sdf_scale));
}

Viewport::SDFScale Viewport::get_sdf_scale() const {
	ERR_READ_THREAD_GUARD_V(SDF_SCALE_100_PERCENT);
	return sdf_scale;
}

Transform2D Viewport::get_screen_transform() const {
	ERR_READ_THREAD_GUARD_V(Transform2D());
	return get_screen_transform_internal();
}

Transform2D Viewport::get_screen_transform_internal(bool in_absolute_position) const {
	ERR_READ_THREAD_GUARD_V(Transform2D());
	return get_final_transform();
}

void Viewport::update_mouse_cursor_state() {
	// Updates need to happen in Window, because SubViewportContainers might be hidden behind other Controls.
	Window *base_window = get_base_window();
	if (base_window) {
		base_window->update_mouse_cursor_state();
	}
}

void Viewport::set_canvas_cull_mask(uint32_t in_canvas_cull_mask) {
	ERR_MAIN_THREAD_GUARD;
	canvas_cull_mask = in_canvas_cull_mask;
	RenderingSystem::get_singleton()->viewport_set_canvas_cull_mask(viewport, canvas_cull_mask);
}

uint32_t Viewport::get_canvas_cull_mask() const {
	ERR_READ_THREAD_GUARD_V(0);
	return canvas_cull_mask;
}

void Viewport::set_canvas_cull_mask_bit(uint32_t in_layer, bool in_enable) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_UNSIGNED_INDEX(in_layer, 32);
	if (in_enable) {
		set_canvas_cull_mask(canvas_cull_mask | (1 << in_layer));
	} else {
		set_canvas_cull_mask(canvas_cull_mask & (~(1 << in_layer)));
	}
}

bool Viewport::get_canvas_cull_mask_bit(uint32_t in_layer) const {
	ERR_READ_THREAD_GUARD_V(false);
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_layer, 32, false);
	return (canvas_cull_mask & (1 << in_layer));
}

#ifdef DEBUG_ENABLED
bool Viewport::is_visible_subviewport() const {
	if (!is_sub_viewport()) {
		return true;
	}
	SubViewportContainer *container = Object::cast_to<SubViewportContainer>(get_parent());
	return container && container->is_visible_in_stage();
}
#endif // DEBUG_ENABLED

void Viewport::_update_audio_listener_2d() {
	if (AudioSystem::get_singleton()) {
		AudioSystem::get_singleton()->notify_listener_changed();
	}
}

#ifndef PLANAR_DISABLED
void Viewport::_audio_listener_2d_set(AudioListener2D *in_audio_listener) {
	if (audio_listener_2d == in_audio_listener) {
		return;
	} else if (audio_listener_2d) {
		audio_listener_2d->clear_current();
	}
	audio_listener_2d = in_audio_listener;
}

void Viewport::_audio_listener_2d_remove(AudioListener2D *in_audio_listener) {
	if (audio_listener_2d == in_audio_listener) {
		audio_listener_2d = nullptr;
	}
}

void Viewport::_camera_2d_set(Camera2D *in_camera_2d) {
#if DEBUG_ENABLED
	if (is_camera_2d_override_enabled()) {
		camera_2d_override.set_overridden_camera(in_camera_2d);
		return;
	}
#endif // DEBUG_ENABLED

	camera_2d = in_camera_2d;
}

#ifndef PHYSICS_PLANAR_DISABLED
static ObjectID hovered_collider(const ObjectID &in_key) {
	return in_key;
}

static ObjectID hovered_collider(const Pair<ObjectID, int> &in_key) {
	return in_key.first;
}

// Which hovers to end. A sweep of all of them can spare the ones still running.
struct HoverSweep {
	bool all_frames = false;
	bool paused_only = false;
	uint64_t frame = 0;
};

// Lists the hovers to drop, and among them the ones whose collider must hear it.
template <typename Key>
static void list_stale_hovers(const HashMap<Key, uint64_t> &in_hovered, const HoverSweep &in_sweep, LocalVector<Key> &out_stale, LocalVector<Key> &out_exited) {
	for (const KeyValue<Key, uint64_t> &entry : in_hovered) {
		if (!in_sweep.all_frames && entry.value == in_sweep.frame) {
			continue;
		}
		CollisionObject2D *object = Object::cast_to<CollisionObject2D>(ObjectRegistry::get_instance(hovered_collider(entry.key)));
		if (object && object->is_inside_stage()) {
			if (in_sweep.all_frames && in_sweep.paused_only && object->can_run()) {
				continue;
			}
			out_exited.push_back(entry.key);
		}
		out_stale.push_back(entry.key);
	}
}

void Viewport::_cleanup_mouseover_colliders(bool in_clean_all_frames, bool in_paused_only, uint64_t in_frame_reference) {
	const HoverSweep sweep = { in_clean_all_frames, in_paused_only, in_frame_reference };

	LocalVector<ObjectID> stale;
	LocalVector<ObjectID> exited;
	list_stale_hovers(physics_2d_mouseover, sweep, stale, exited);
	for (const ObjectID &id : stale) {
		physics_2d_mouseover.erase(id);
	}

	LocalVector<Pair<ObjectID, int>> stale_shapes;
	LocalVector<Pair<ObjectID, int>> exited_shapes;
	list_stale_hovers(physics_2d_shape_mouseover, sweep, stale_shapes, exited_shapes);
	for (const Pair<ObjectID, int> &shape : stale_shapes) {
		physics_2d_shape_mouseover.erase(shape);
	}

	// Callbacks run once both maps are settled. One can free another collider.
	for (const ObjectID &id : exited) {
		CollisionObject2D *object = Object::cast_to<CollisionObject2D>(ObjectRegistry::get_instance(id));
		if (object) {
			object->_mouse_exit();
		}
	}
	for (const Pair<ObjectID, int> &shape : exited_shapes) {
		CollisionObject2D *object = Object::cast_to<CollisionObject2D>(ObjectRegistry::get_instance(shape.first));
		if (object) {
			object->_mouse_shape_exit(shape.second);
		}
	}
}
#endif // PHYSICS_PLANAR_DISABLED

AudioListener2D *Viewport::get_audio_listener_2d() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	return audio_listener_2d;
}

void Viewport::set_as_audio_listener_2d(bool in_enable) {
	ERR_MAIN_THREAD_GUARD;
	if (in_enable == is_audio_listener_2d_enabled) {
		return;
	}

	is_audio_listener_2d_enabled = in_enable;
	_update_audio_listener_2d();
}

bool Viewport::is_audio_listener_2d() const {
	ERR_READ_THREAD_GUARD_V(false);
	return is_audio_listener_2d_enabled;
}

Camera2D *Viewport::get_camera_2d() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	return camera_2d;
}

void Viewport::assign_next_enabled_camera_2d(const StringName &in_camera_group) {
	ERR_MAIN_THREAD_GUARD;
	Camera2D *next = nullptr;
	for (Entity *member : get_stage()->get_entities_in_group(in_camera_group)) {
		Camera2D *camera = Object::cast_to<Camera2D>(member);
		if (camera && camera->is_enabled()) {
			next = camera;
			break;
		}
	}

	_camera_2d_set(next);
	// Without a camera the view goes back to the origin.
	if (!camera_2d) {
		set_canvas_transform(Transform2D());
	}
}

#if DEBUG_ENABLED
void Viewport::enable_camera_2d_override(bool in_enable) {
	ERR_MAIN_THREAD_GUARD;

	if (in_enable) {
		camera_2d_override.enable(this, camera_2d);
	} else {
		camera_2d_override.disable(camera_2d);
	}
}

bool Viewport::is_camera_2d_override_enabled() const {
	ERR_READ_THREAD_GUARD_V(false);
	return camera_2d_override.is_enabled();
}

Camera2D *Viewport::get_overridden_camera_2d() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	RETURN_VALUE_IF(!camera_2d_override.is_enabled(), nullptr);
	return camera_2d_override.get_overridden_camera();
}

Camera2D *Viewport::get_override_camera_2d() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	RETURN_VALUE_IF(!camera_2d_override.is_enabled(), nullptr);
	return camera_2d_override.is_enabled() ? get_camera_2d() : nullptr;
}
#endif // DEBUG_ENABLED
#endif // PLANAR_DISABLED

#ifndef SPATIAL_DISABLED
AudioListener3D *Viewport::get_audio_listener_3d() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	return audio_listener_3d;
}

void Viewport::set_as_audio_listener_3d(bool in_enable) {
	ERR_MAIN_THREAD_GUARD;
	if (in_enable == is_audio_listener_3d_enabled) {
		return;
	}

	is_audio_listener_3d_enabled = in_enable;
	_update_audio_listener_3d();
}

bool Viewport::is_audio_listener_3d() const {
	ERR_READ_THREAD_GUARD_V(false);
	return is_audio_listener_3d_enabled;
}

void Viewport::_update_audio_listener_3d() {
	if (AudioSystem::get_singleton()) {
		AudioSystem::get_singleton()->notify_listener_changed();
	}
}

void Viewport::_listener_transform_3d_changed_notify() {
}

void Viewport::_audio_listener_3d_set(AudioListener3D *in_listener) {
	if (audio_listener_3d == in_listener) {
		return;
	}

	audio_listener_3d = in_listener;

	_update_audio_listener_3d();
	_listener_transform_3d_changed_notify();
}

bool Viewport::_audio_listener_3d_add(AudioListener3D *in_listener) {
	audio_listener_3d_set.insert(in_listener);
	return audio_listener_3d_set.size() == 1;
}

void Viewport::_audio_listener_3d_remove(AudioListener3D *in_listener) {
	audio_listener_3d_set.erase(in_listener);
	if (audio_listener_3d == in_listener) {
		audio_listener_3d = nullptr;
	}
}

void Viewport::_audio_listener_3d_make_next_current(AudioListener3D *in_exclude) {
	// With no listener left the camera hears again.
	if (audio_listener_3d_set.is_empty()) {
		if (camera_3d != nullptr) {
			_update_audio_listener_3d();
			_camera_3d_transform_changed_notify();
		}
		return;
	}
	for (AudioListener3D *listener : audio_listener_3d_set) {
		if (audio_listener_3d != nullptr) {
			return;
		}
		if (listener != in_exclude && listener->is_inside_stage()) {
			listener->make_current();
		}
	}
}

#ifndef PHYSICS_SPATIAL_DISABLED
void Viewport::_collision_object_3d_input_event(CollisionObject3D *in_object, Camera3D *in_camera, const Ref<InputEvent> &in_input_event, const Vector3 &in_pos_arg, const Vector3 &in_normal, int in_shape) {
	RETURN_IF_NULL(in_object);
	RETURN_IF_NULL(in_camera);
	if (!in_object->is_inside_stage() || !in_camera->is_inside_stage()) {
		physics_last_id = ObjectID();
		return;
	}

	Transform3D object_transform = in_object->get_global_transform();
	Transform3D camera_transform = in_camera->get_global_transform();
	ObjectID id = in_object->get_instance_id();

	// Avoid sending the fake event unnecessarily if nothing really changed in the context.
	if (object_transform == physics_last_object_transform && camera_transform == physics_last_camera_transform && physics_last_id == id) {
		Ref<InputEventMouseMotion> mm = in_input_event;
		if (mm.is_valid() && mm->get_device() == InputEvent::DEVICE_ID_INTERNAL) {
			return; // Discarded.
		}
	}
	in_object->_input_event_call(camera_3d, in_input_event, in_pos_arg, in_normal, in_shape);
	physics_last_object_transform = object_transform;
	physics_last_camera_transform = camera_transform;
	physics_last_id = id;
}
#endif // PHYSICS_SPATIAL_DISABLED

Camera3D *Viewport::get_camera_3d() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	return camera_3d;
}

void Viewport::_camera_3d_transform_changed_notify() {
}

void Viewport::_camera_3d_set(Camera3D *in_camera) {
	if (camera_3d == in_camera) {
		return;
	}
#if DEBUG_ENABLED
	if (is_camera_3d_override_enabled()) {
		camera_3d_override.set_overridden_camera(in_camera);
		return;
	}
#endif // DEBUG_ENABLED

	if (camera_3d) {
		camera_3d->notification(Camera3D::NOTIFICATION_LOST_CURRENT);
	}
	camera_3d = in_camera;
	RenderingSystem::get_singleton()->viewport_attach_camera(viewport, camera_3d ? camera_3d->get_camera() : RID());
	if (camera_3d) {
		camera_3d->notification(Camera3D::NOTIFICATION_BECAME_CURRENT);
	}
	_update_audio_listener_3d();
	_camera_3d_transform_changed_notify();
}

bool Viewport::_camera_3d_add(Camera3D *in_camera) {
	camera_3d_set.insert(in_camera);
	return camera_3d_set.size() == 1;
}

void Viewport::_camera_3d_remove(Camera3D *in_camera) {
	camera_3d_set.erase(in_camera);
	if (camera_3d == in_camera) {
		_camera_3d_set(nullptr);
	}
}

void Viewport::_camera_3d_make_next_current(Camera3D *in_exclude) {
	for (Camera3D *camera : camera_3d_set) {
		if (camera_3d != nullptr) {
			return;
		}
		if (camera != in_exclude && camera->is_inside_stage()) {
			camera->make_current();
		}
	}
}

#if DEBUG_ENABLED
void Viewport::enable_camera_3d_override(bool in_enable) {
	ERR_MAIN_THREAD_GUARD;

	if (in_enable) {
		camera_3d_override.enable(this, camera_3d);
	} else {
		camera_3d_override.disable(camera_3d);
	}
}

bool Viewport::is_camera_3d_override_enabled() const {
	ERR_READ_THREAD_GUARD_V(false);
	return camera_3d_override.is_enabled();
}

Camera3D *Viewport::get_overridden_camera_3d() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	RETURN_VALUE_IF(!camera_3d_override.is_enabled(), nullptr);
	return camera_3d_override.get_overridden_camera();
}

Camera3D *Viewport::get_override_camera_3d() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	RETURN_VALUE_IF(!camera_3d_override.is_enabled(), nullptr);
	return get_camera_3d();
}
#endif //DEBUG_ENABLED

void Viewport::set_disable_spatial(bool in_disable) {
	ERR_MAIN_THREAD_GUARD;
	disable_spatial = in_disable;
	RenderingSystem::get_singleton()->viewport_set_disable_spatial(viewport, disable_spatial);
}

bool Viewport::is_spatial_disabled() const {
	ERR_READ_THREAD_GUARD_V(false);
	return disable_spatial;
}

Ref<World3D> Viewport::get_world_3d() const {
	ERR_READ_THREAD_GUARD_V(Ref<World3D>());
	return world_3d;
}

Ref<World3D> Viewport::find_world_3d() const {
	ERR_READ_THREAD_GUARD_V(Ref<World3D>());
	if (own_world_3d.is_valid()) {
		return own_world_3d;
	}
	if (world_3d.is_valid() || !parent) {
		return world_3d;
	}
	return parent->find_world_3d();
}

void Viewport::_leave_world_3d() {
	if (is_inside_stage()) {
		_propagate_world_3d(this, Entity3D::NOTIFICATION_EXIT_WORLD);
	}
}

void Viewport::_enter_world_3d() {
	if (is_inside_stage()) {
		_propagate_world_3d(this, Entity3D::NOTIFICATION_ENTER_WORLD);
		const Ref<World3D> found = find_world_3d();
		RenderingSystem::get_singleton()->viewport_set_scenario(viewport, found.is_valid() ? found->get_scenario() : RID());
	}
	_update_audio_listener_3d();
}

// The own world is a copy of the assigned one that follows its changes.
void Viewport::_make_own_world_3d() {
	if (world_3d.is_null()) {
		own_world_3d.instantiate();
		return;
	}
	own_world_3d = world_3d->duplicate();
	world_3d->connect_changed(member_callable(this, &Viewport::_own_world_3d_changed));
}

void Viewport::set_world_3d(const Ref<World3D> &in_world_3d) {
	ERR_MAIN_THREAD_GUARD;
	if (world_3d == in_world_3d) {
		return;
	}
	_leave_world_3d();

	if (own_world_3d.is_valid() && world_3d.is_valid()) {
		world_3d->disconnect_changed(member_callable(this, &Viewport::_own_world_3d_changed));
	}
	world_3d = in_world_3d;
	if (own_world_3d.is_valid()) {
		_make_own_world_3d();
	}
	_enter_world_3d();
}

void Viewport::_own_world_3d_changed() {
	RETURN_IF(world_3d.is_null());
	RETURN_IF(own_world_3d.is_null());

	_leave_world_3d();
	own_world_3d = world_3d->duplicate();
	_enter_world_3d();
}

void Viewport::set_use_own_world_3d(bool in_use_own_world_3d) {
	ERR_MAIN_THREAD_GUARD;
	if (in_use_own_world_3d == own_world_3d.is_valid()) {
		return;
	}
	_leave_world_3d();

	if (in_use_own_world_3d) {
		_make_own_world_3d();
	} else {
		own_world_3d = Ref<World3D>();
		if (world_3d.is_valid()) {
			world_3d->disconnect_changed(member_callable(this, &Viewport::_own_world_3d_changed));
		}
	}
	_enter_world_3d();
}

bool Viewport::is_using_own_world_3d() const {
	ERR_READ_THREAD_GUARD_V(false);
	return own_world_3d.is_valid();
}

// Tells every 3D node below about the world, down to viewports with their own.
void Viewport::_propagate_world_3d(Entity *in_node_arg, int in_what) {
	if (in_node_arg != this) {
		// Entering and leaving the stage can be half done.
		if (!in_node_arg->is_inside_stage()) {
			return;
		}
		if (Object::cast_to<Entity3D>(in_node_arg) || Object::cast_to<WorldEnvironment>(in_node_arg)) {
			in_node_arg->notification(in_what);
		} else {
			const Viewport *inner = Object::cast_to<Viewport>(in_node_arg);
			if (inner && (inner->world_3d.is_valid() || inner->own_world_3d.is_valid())) {
				return;
			}
		}
	}
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_propagate_world_3d(in_node_arg->get_child(i), in_what);
	}
}

#ifndef XR_DISABLED
void Viewport::set_use_xr(bool in_use_xr) {
	ERR_MAIN_THREAD_GUARD;
	if (use_xr == in_use_xr) {
		return;
	}
	use_xr = in_use_xr;
	RS::get_singleton()->viewport_set_use_xr(viewport, use_xr);

	bool polls_size = false;
#ifndef XR_DISABLED
	// Only the main XR viewport has this on. Its size follows the headset.
	if (use_xr) {
		_check_xr_size();
		polls_size = true;
	}
#endif // XR_DISABLED
	set_internal_frame_enabled(polls_size);
	if (!polls_size) {
		// Hand back the textures the headset was rendering into.
		const RID target = RS::get_singleton()->viewport_get_render_target(viewport);
		RSG::texture_storage->render_target_set_override(target, RID(), RID(), RID(), RID());
	}
	notify_property_list_changed();
}

bool Viewport::is_using_xr() const {
	ERR_READ_THREAD_GUARD_V(false);
	return use_xr;
}
#endif // XR_DISABLED

void Viewport::set_scaling_3d_mode(Scaling3DMode in_scaling_3d_mode) {
	ERR_MAIN_THREAD_GUARD;
	if (scaling_3d_mode == in_scaling_3d_mode) {
		return;
	}

	scaling_3d_mode = in_scaling_3d_mode;
	RS::get_singleton()->viewport_set_scaling_3d_mode(viewport, (RenderingSystemEnums::ViewportScaling3DMode)(int)in_scaling_3d_mode);
}

Viewport::Scaling3DMode Viewport::get_scaling_3d_mode() const {
	ERR_READ_THREAD_GUARD_V(SCALING_3D_MODE_BILINEAR);
	return scaling_3d_mode;
}

void Viewport::set_scaling_3d_scale(float in_scaling_3d_scale) {
	ERR_MAIN_THREAD_GUARD;
	// Clamp to reasonable values that are actually useful.
	// Values above 2.0 don't serve a practical purpose since the viewport
	// isn't displayed with mipmaps.
	scaling_3d_scale = CLAMP(in_scaling_3d_scale, 0.1, 2.0);

	RS::get_singleton()->viewport_set_scaling_3d_scale(viewport, scaling_3d_scale);
}

float Viewport::get_scaling_3d_scale() const {
	ERR_READ_THREAD_GUARD_V(0);
	return scaling_3d_scale;
}

void Viewport::set_scaling_3d_target_fps(int in_target_fps) {
	ERR_MAIN_THREAD_GUARD;
	scaling_3d_target_fps = MAX(in_target_fps, 0);
	RS::get_singleton()->viewport_set_dynamic_resolution(viewport, scaling_3d_target_fps, scaling_3d_min_scale);
}

int Viewport::get_scaling_3d_target_fps() const {
	ERR_READ_THREAD_GUARD_V(0);
	return scaling_3d_target_fps;
}

void Viewport::set_scaling_3d_min_scale(float in_min_scale) {
	ERR_MAIN_THREAD_GUARD;
	scaling_3d_min_scale = CLAMP(in_min_scale, 0.1, 2.0);
	RS::get_singleton()->viewport_set_dynamic_resolution(viewport, scaling_3d_target_fps, scaling_3d_min_scale);
}

float Viewport::get_scaling_3d_min_scale() const {
	ERR_READ_THREAD_GUARD_V(0);
	return scaling_3d_min_scale;
}

void Viewport::set_fsr_sharpness(float in_fsr_sharpness) {
	ERR_MAIN_THREAD_GUARD;
	if (fsr_sharpness == in_fsr_sharpness) {
		return;
	}

	if (in_fsr_sharpness < 0.0f) {
		in_fsr_sharpness = 0.0f;
	}

	fsr_sharpness = in_fsr_sharpness;
	RS::get_singleton()->viewport_set_fsr_sharpness(viewport, in_fsr_sharpness);
}

float Viewport::get_fsr_sharpness() const {
	ERR_READ_THREAD_GUARD_V(0);
	return fsr_sharpness;
}

void Viewport::set_texture_mipmap_bias(float in_texture_mipmap_bias) {
	ERR_MAIN_THREAD_GUARD;
	if (texture_mipmap_bias == in_texture_mipmap_bias) {
		return;
	}

	texture_mipmap_bias = in_texture_mipmap_bias;
	RS::get_singleton()->viewport_set_texture_mipmap_bias(viewport, in_texture_mipmap_bias);
}

float Viewport::get_texture_mipmap_bias() const {
	ERR_READ_THREAD_GUARD_V(0);
	return texture_mipmap_bias;
}

void Viewport::set_anisotropic_filtering_level(AnisotropicFiltering in_anisotropic_filtering_level) {
	ERR_MAIN_THREAD_GUARD;
	if (anisotropic_filtering_level == in_anisotropic_filtering_level) {
		return;
	}

	anisotropic_filtering_level = in_anisotropic_filtering_level;
	RS::get_singleton()->viewport_set_anisotropic_filtering_level(viewport, (RenderingSystemEnums::ViewportAnisotropicFiltering)(int)in_anisotropic_filtering_level);
}

Viewport::AnisotropicFiltering Viewport::get_anisotropic_filtering_level() const {
	ERR_READ_THREAD_GUARD_V(ANISOTROPY_DISABLED);
	return anisotropic_filtering_level;
}

#endif // SPATIAL_DISABLED

void Viewport::_propagate_world_2d_changed(Entity *in_node_arg) {
	if (in_node_arg != this) {
		if (Object::cast_to<CanvasItem>(in_node_arg)) {
			in_node_arg->notification(CanvasItem::NOTIFICATION_WORLD_2D_CHANGED);
		} else {
			const Viewport *inner = Object::cast_to<Viewport>(in_node_arg);
			if (inner && inner->world_2d.is_valid()) {
				return;
			}
		}
	}
	for (int i = 0; i < in_node_arg->get_child_count(); ++i) {
		_propagate_world_2d_changed(in_node_arg->get_child(i));
	}
}

void Viewport::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_world_2d", "world_2d"), &Viewport::set_world_2d);
	ClassRegistry::bind_method(D_METHOD("get_world_2d"), &Viewport::get_world_2d);
	ClassRegistry::bind_method(D_METHOD("find_world_2d"), &Viewport::find_world_2d);

	ClassRegistry::bind_method(D_METHOD("set_canvas_transform", "xform"), &Viewport::set_canvas_transform);
	ClassRegistry::bind_method(D_METHOD("get_canvas_transform"), &Viewport::get_canvas_transform);

	ClassRegistry::bind_method(D_METHOD("set_global_canvas_transform", "xform"), &Viewport::set_global_canvas_transform);
	ClassRegistry::bind_method(D_METHOD("get_global_canvas_transform"), &Viewport::get_global_canvas_transform);
	ClassRegistry::bind_method(D_METHOD("get_stretch_transform"), &Viewport::get_stretch_transform);
	ClassRegistry::bind_method(D_METHOD("get_final_transform"), &Viewport::get_final_transform);
	ClassRegistry::bind_method(D_METHOD("get_screen_transform"), &Viewport::get_screen_transform);

	ClassRegistry::bind_method(D_METHOD("get_visible_rect"), &Viewport::get_visible_rect);
	ClassRegistry::bind_method(D_METHOD("set_transparent_background", "enable"), &Viewport::set_transparent_background);
	ClassRegistry::bind_method(D_METHOD("has_transparent_background"), &Viewport::has_transparent_background);
	ClassRegistry::bind_method(D_METHOD("set_use_hdr_2d", "enable"), &Viewport::set_use_hdr_2d);
	ClassRegistry::bind_method(D_METHOD("is_using_hdr_2d"), &Viewport::is_using_hdr_2d);

	ClassRegistry::bind_method(D_METHOD("set_msaa_2d", "msaa"), &Viewport::set_msaa_2d);
	ClassRegistry::bind_method(D_METHOD("get_msaa_2d"), &Viewport::get_msaa_2d);

	ClassRegistry::bind_method(D_METHOD("set_msaa_3d", "msaa"), &Viewport::set_msaa_3d);
	ClassRegistry::bind_method(D_METHOD("get_msaa_3d"), &Viewport::get_msaa_3d);

	ClassRegistry::bind_method(D_METHOD("set_screen_space_aa", "screen_space_aa"), &Viewport::set_screen_space_aa);
	ClassRegistry::bind_method(D_METHOD("get_screen_space_aa"), &Viewport::get_screen_space_aa);

	ClassRegistry::bind_method(D_METHOD("set_use_taa", "enable"), &Viewport::set_use_taa);
	ClassRegistry::bind_method(D_METHOD("is_using_taa"), &Viewport::is_using_taa);

	ClassRegistry::bind_method(D_METHOD("set_use_debanding", "enable"), &Viewport::set_use_debanding);
	ClassRegistry::bind_method(D_METHOD("is_using_debanding"), &Viewport::is_using_debanding);

	ClassRegistry::bind_method(D_METHOD("set_use_occlusion_culling", "enable"), &Viewport::set_use_occlusion_culling);
	ClassRegistry::bind_method(D_METHOD("is_using_occlusion_culling"), &Viewport::is_using_occlusion_culling);

	ClassRegistry::bind_method(D_METHOD("set_debug_draw", "debug_draw"), &Viewport::set_debug_draw);
	ClassRegistry::bind_method(D_METHOD("get_debug_draw"), &Viewport::get_debug_draw);

	ClassRegistry::bind_method(D_METHOD("set_use_oversampling", "enable"), &Viewport::set_use_oversampling);
	ClassRegistry::bind_method(D_METHOD("is_using_oversampling"), &Viewport::is_using_oversampling);

	ClassRegistry::bind_method(D_METHOD("set_oversampling_override", "oversampling"), &Viewport::set_oversampling_override);
	ClassRegistry::bind_method(D_METHOD("get_oversampling_override"), &Viewport::get_oversampling_override);

	ClassRegistry::bind_method(D_METHOD("get_oversampling"), &Viewport::get_oversampling);

	ClassRegistry::bind_method(D_METHOD("get_render_info", "type", "info"), &Viewport::get_render_info);

	ClassRegistry::bind_method(D_METHOD("get_texture"), &Viewport::get_texture);

#if !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)
	ClassRegistry::bind_method(D_METHOD("set_physics_object_picking", "enable"), &Viewport::set_physics_object_picking);
	ClassRegistry::bind_method(D_METHOD("get_physics_object_picking"), &Viewport::get_physics_object_picking);
	ClassRegistry::bind_method(D_METHOD("set_physics_object_picking_sort", "enable"), &Viewport::set_physics_object_picking_sort);
	ClassRegistry::bind_method(D_METHOD("get_physics_object_picking_sort"), &Viewport::get_physics_object_picking_sort);
	ClassRegistry::bind_method(D_METHOD("set_physics_object_picking_first_only", "enable"), &Viewport::set_physics_object_picking_first_only);
	ClassRegistry::bind_method(D_METHOD("get_physics_object_picking_first_only"), &Viewport::get_physics_object_picking_first_only);
#endif // !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)

	ClassRegistry::bind_method(D_METHOD("get_viewport_rid"), &Viewport::get_viewport_rid);
	ClassRegistry::bind_method(D_METHOD("push_text_input", "text"), &Viewport::push_text_input);
	ClassRegistry::bind_method(D_METHOD("push_input", "event", "in_local_coords"), &Viewport::push_input, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("notify_mouse_entered"), &Viewport::notify_mouse_entered);
	ClassRegistry::bind_method(D_METHOD("notify_mouse_exited"), &Viewport::notify_mouse_exited);

	ClassRegistry::bind_method(D_METHOD("get_mouse_position"), &Viewport::get_mouse_position);
	ClassRegistry::bind_method(D_METHOD("warp_mouse", "position"), &Viewport::warp_mouse);
	ClassRegistry::bind_method(D_METHOD("update_mouse_cursor_state"), &Viewport::update_mouse_cursor_state);

	ClassRegistry::bind_method(D_METHOD("gui_cancel_drag"), &Viewport::gui_cancel_drag);
	ClassRegistry::bind_method(D_METHOD("gui_get_drag_data"), &Viewport::gui_get_drag_data);
	ClassRegistry::bind_method(D_METHOD("gui_get_drag_description"), &Viewport::gui_get_drag_description);
	ClassRegistry::bind_method(D_METHOD("gui_set_drag_description", "description"), &Viewport::gui_set_drag_description);
	ClassRegistry::bind_method(D_METHOD("gui_is_dragging"), &Viewport::gui_is_dragging);
	ClassRegistry::bind_method(D_METHOD("gui_is_drag_successful"), &Viewport::gui_is_drag_successful);

	ClassRegistry::bind_method(D_METHOD("gui_release_focus"), &Viewport::gui_release_focus);
	ClassRegistry::bind_method(D_METHOD("gui_get_focus_owner"), &Viewport::gui_get_focus_owner);
	ClassRegistry::bind_method(D_METHOD("gui_get_hovered_control"), &Viewport::gui_get_hovered_control);

	ClassRegistry::bind_method(D_METHOD("set_disable_input", "disable"), &Viewport::set_disable_input);
	ClassRegistry::bind_method(D_METHOD("is_input_disabled"), &Viewport::is_input_disabled);

	ClassRegistry::bind_method(D_METHOD("_gui_remove_focus_for_window"), &Viewport::_gui_remove_focus_for_window);

	ClassRegistry::bind_method(D_METHOD("set_positional_shadow_atlas_size", "size"), &Viewport::set_positional_shadow_atlas_size);
	ClassRegistry::bind_method(D_METHOD("get_positional_shadow_atlas_size"), &Viewport::get_positional_shadow_atlas_size);

	ClassRegistry::bind_method(D_METHOD("set_positional_shadow_atlas_16_bits", "enable"), &Viewport::set_positional_shadow_atlas_16_bits);
	ClassRegistry::bind_method(D_METHOD("get_positional_shadow_atlas_16_bits"), &Viewport::get_positional_shadow_atlas_16_bits);

	ClassRegistry::bind_method(D_METHOD("set_snap_controls_to_pixels", "enabled"), &Viewport::set_snap_controls_to_pixels);
	ClassRegistry::bind_method(D_METHOD("is_snap_controls_to_pixels_enabled"), &Viewport::is_snap_controls_to_pixels_enabled);

	ClassRegistry::bind_method(D_METHOD("set_snap_2d_transforms_to_pixel", "enabled"), &Viewport::set_snap_2d_transforms_to_pixel);
	ClassRegistry::bind_method(D_METHOD("is_snap_2d_transforms_to_pixel_enabled"), &Viewport::is_snap_2d_transforms_to_pixel_enabled);

	ClassRegistry::bind_method(D_METHOD("set_snap_2d_vertices_to_pixel", "enabled"), &Viewport::set_snap_2d_vertices_to_pixel);
	ClassRegistry::bind_method(D_METHOD("is_snap_2d_vertices_to_pixel_enabled"), &Viewport::is_snap_2d_vertices_to_pixel_enabled);

	ClassRegistry::bind_method(D_METHOD("set_positional_shadow_atlas_quadrant_subdiv", "quadrant", "subdiv"), &Viewport::set_positional_shadow_atlas_quadrant_subdiv);
	ClassRegistry::bind_method(D_METHOD("get_positional_shadow_atlas_quadrant_subdiv", "quadrant"), &Viewport::get_positional_shadow_atlas_quadrant_subdiv);

	ClassRegistry::bind_method(D_METHOD("set_input_as_handled"), &Viewport::set_input_as_handled);
	ClassRegistry::bind_method(D_METHOD("is_input_handled"), &Viewport::is_input_handled);

	ClassRegistry::bind_method(D_METHOD("set_handle_input_locally", "enable"), &Viewport::set_handle_input_locally);
	ClassRegistry::bind_method(D_METHOD("is_handling_input_locally"), &Viewport::is_handling_input_locally);

	ClassRegistry::bind_method(D_METHOD("set_default_canvas_item_texture_filter", "mode"), &Viewport::set_default_canvas_item_texture_filter);
	ClassRegistry::bind_method(D_METHOD("get_default_canvas_item_texture_filter"), &Viewport::get_default_canvas_item_texture_filter);

	ClassRegistry::bind_method(D_METHOD("set_embedding_subwindows", "enable"), &Viewport::set_embedding_subwindows);
	ClassRegistry::bind_method(D_METHOD("is_embedding_subwindows"), &Viewport::is_embedding_subwindows);
	ClassRegistry::bind_method(D_METHOD("get_embedded_subwindows"), &Viewport::get_embedded_subwindows);

	ClassRegistry::bind_method(D_METHOD("set_drag_threshold", "threshold"), &Viewport::set_drag_threshold);
	ClassRegistry::bind_method(D_METHOD("get_drag_threshold"), &Viewport::get_drag_threshold);

	ClassRegistry::bind_method(D_METHOD("set_canvas_cull_mask", "mask"), &Viewport::set_canvas_cull_mask);
	ClassRegistry::bind_method(D_METHOD("get_canvas_cull_mask"), &Viewport::get_canvas_cull_mask);

	ClassRegistry::bind_method(D_METHOD("set_canvas_cull_mask_bit", "layer", "enable"), &Viewport::set_canvas_cull_mask_bit);
	ClassRegistry::bind_method(D_METHOD("get_canvas_cull_mask_bit", "layer"), &Viewport::get_canvas_cull_mask_bit);

	ClassRegistry::bind_method(D_METHOD("set_default_canvas_item_texture_repeat", "mode"), &Viewport::set_default_canvas_item_texture_repeat);
	ClassRegistry::bind_method(D_METHOD("get_default_canvas_item_texture_repeat"), &Viewport::get_default_canvas_item_texture_repeat);

	ClassRegistry::bind_method(D_METHOD("set_sdf_oversize", "oversize"), &Viewport::set_sdf_oversize);
	ClassRegistry::bind_method(D_METHOD("get_sdf_oversize"), &Viewport::get_sdf_oversize);

	ClassRegistry::bind_method(D_METHOD("set_sdf_scale", "scale"), &Viewport::set_sdf_scale);
	ClassRegistry::bind_method(D_METHOD("get_sdf_scale"), &Viewport::get_sdf_scale);

	ClassRegistry::bind_method(D_METHOD("set_mesh_lod_threshold", "pixels"), &Viewport::set_mesh_lod_threshold);
	ClassRegistry::bind_method(D_METHOD("get_mesh_lod_threshold"), &Viewport::get_mesh_lod_threshold);

#if !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)
	ClassRegistry::bind_method(D_METHOD("_process_picking"), &Viewport::_process_picking);
#endif // !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)

#ifndef PLANAR_DISABLED
	ClassRegistry::bind_method(D_METHOD("set_as_audio_listener_2d", "enable"), &Viewport::set_as_audio_listener_2d);
	ClassRegistry::bind_method(D_METHOD("is_audio_listener_2d"), &Viewport::is_audio_listener_2d);
	ClassRegistry::bind_method(D_METHOD("get_audio_listener_2d"), &Viewport::get_audio_listener_2d);
	ClassRegistry::bind_method(D_METHOD("get_camera_2d"), &Viewport::get_camera_2d);
#endif // PLANAR_DISABLED

#ifndef SPATIAL_DISABLED
	ClassRegistry::bind_method(D_METHOD("set_world_3d", "world_3d"), &Viewport::set_world_3d);
	ClassRegistry::bind_method(D_METHOD("get_world_3d"), &Viewport::get_world_3d);
	ClassRegistry::bind_method(D_METHOD("find_world_3d"), &Viewport::find_world_3d);

	ClassRegistry::bind_method(D_METHOD("set_use_own_world_3d", "enable"), &Viewport::set_use_own_world_3d);
	ClassRegistry::bind_method(D_METHOD("is_using_own_world_3d"), &Viewport::is_using_own_world_3d);

	ClassRegistry::bind_method(D_METHOD("get_audio_listener_3d"), &Viewport::get_audio_listener_3d);
	ClassRegistry::bind_method(D_METHOD("get_camera_3d"), &Viewport::get_camera_3d);
	ClassRegistry::bind_method(D_METHOD("set_as_audio_listener_3d", "enable"), &Viewport::set_as_audio_listener_3d);
	ClassRegistry::bind_method(D_METHOD("is_audio_listener_3d"), &Viewport::is_audio_listener_3d);

	ClassRegistry::bind_method(D_METHOD("set_disable_spatial", "disable"), &Viewport::set_disable_spatial);
	ClassRegistry::bind_method(D_METHOD("is_spatial_disabled"), &Viewport::is_spatial_disabled);

#ifndef XR_DISABLED
	ClassRegistry::bind_method(D_METHOD("set_use_xr", "use"), &Viewport::set_use_xr);
	ClassRegistry::bind_method(D_METHOD("is_using_xr"), &Viewport::is_using_xr);
#endif // XR_DISABLED

	ClassRegistry::bind_method(D_METHOD("set_scaling_3d_target_fps", "target_fps"), &Viewport::set_scaling_3d_target_fps);
	ClassRegistry::bind_method(D_METHOD("get_scaling_3d_target_fps"), &Viewport::get_scaling_3d_target_fps);
	ClassRegistry::bind_method(D_METHOD("set_scaling_3d_min_scale", "min_scale"), &Viewport::set_scaling_3d_min_scale);
	ClassRegistry::bind_method(D_METHOD("get_scaling_3d_min_scale"), &Viewport::get_scaling_3d_min_scale);
	ClassRegistry::bind_method(D_METHOD("set_scaling_3d_mode", "scaling_3d_mode"), &Viewport::set_scaling_3d_mode);
	ClassRegistry::bind_method(D_METHOD("get_scaling_3d_mode"), &Viewport::get_scaling_3d_mode);

	ClassRegistry::bind_method(D_METHOD("set_scaling_3d_scale", "scale"), &Viewport::set_scaling_3d_scale);
	ClassRegistry::bind_method(D_METHOD("get_scaling_3d_scale"), &Viewport::get_scaling_3d_scale);

	ClassRegistry::bind_method(D_METHOD("set_fsr_sharpness", "fsr_sharpness"), &Viewport::set_fsr_sharpness);
	ClassRegistry::bind_method(D_METHOD("get_fsr_sharpness"), &Viewport::get_fsr_sharpness);

	ClassRegistry::bind_method(D_METHOD("set_texture_mipmap_bias", "texture_mipmap_bias"), &Viewport::set_texture_mipmap_bias);
	ClassRegistry::bind_method(D_METHOD("get_texture_mipmap_bias"), &Viewport::get_texture_mipmap_bias);

	ClassRegistry::bind_method(D_METHOD("set_anisotropic_filtering_level", "anisotropic_filtering_level"), &Viewport::set_anisotropic_filtering_level);
	ClassRegistry::bind_method(D_METHOD("get_anisotropic_filtering_level"), &Viewport::get_anisotropic_filtering_level);

	ClassRegistry::bind_method(D_METHOD("set_vrs_mode", "mode"), &Viewport::set_vrs_mode);
	ClassRegistry::bind_method(D_METHOD("get_vrs_mode"), &Viewport::get_vrs_mode);

	ClassRegistry::bind_method(D_METHOD("set_vrs_update_mode", "mode"), &Viewport::set_vrs_update_mode);
	ClassRegistry::bind_method(D_METHOD("get_vrs_update_mode"), &Viewport::get_vrs_update_mode);

	ClassRegistry::bind_method(D_METHOD("set_vrs_texture", "texture"), &Viewport::set_vrs_texture);
	ClassRegistry::bind_method(D_METHOD("get_vrs_texture"), &Viewport::get_vrs_texture);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "disable_spatial"), "set_disable_spatial", "is_spatial_disabled");
#ifndef XR_DISABLED
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_xr"), "set_use_xr", "is_using_xr");
#endif // XR_DISABLED
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "own_world_3d"), "set_use_own_world_3d", "is_using_own_world_3d");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "world_3d", PROPERTY_HINT_RESOURCE_TYPE, World3D::get_static_class_name()), "set_world_3d", "get_world_3d");
#endif // SPATIAL_DISABLED
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "world_2d", PROPERTY_HINT_RESOURCE_TYPE, World2D::get_static_class_name(), PROPERTY_USAGE_NONE), "set_world_2d", "get_world_2d");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "transparent_bg"), "set_transparent_background", "has_transparent_background");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "handle_input_locally"), "set_handle_input_locally", "is_handling_input_locally");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "snap_2d_transforms_to_pixel"), "set_snap_2d_transforms_to_pixel", "is_snap_2d_transforms_to_pixel_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "snap_2d_vertices_to_pixel"), "set_snap_2d_vertices_to_pixel", "is_snap_2d_vertices_to_pixel_enabled");
	ADD_GROUP("Rendering", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "msaa_2d", PROPERTY_HINT_ENUM, String::utf8("Disabled (Fastest),2× (Average),4× (Slow),8× (Slowest)")), "set_msaa_2d", "get_msaa_2d");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "msaa_3d", PROPERTY_HINT_ENUM, String::utf8("Disabled (Fastest),2× (Average),4× (Slow),8× (Slowest)")), "set_msaa_3d", "get_msaa_3d");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "screen_space_aa", PROPERTY_HINT_ENUM, "Disabled (Fastest),FXAA (Fast),SMAA (Average)"), "set_screen_space_aa", "get_screen_space_aa");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_taa"), "set_use_taa", "is_using_taa");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_debanding"), "set_use_debanding", "is_using_debanding");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_occlusion_culling"), "set_use_occlusion_culling", "is_using_occlusion_culling");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "mesh_lod_threshold", PROPERTY_HINT_RANGE, "0,1024,0.1"), "set_mesh_lod_threshold", "get_mesh_lod_threshold");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "debug_draw", PROPERTY_HINT_ENUM, "Disabled,Unshaded,Lighting,Overdraw,Wireframe,Normal Buffer,VoxelGI Albedo,VoxelGI Lighting,VoxelGI Emission,Shadow Atlas,Directional Shadow Map,Scene Luminance,SSAO,SSIL,Directional Shadow Splits,Decal Atlas,SDFGI Cascades,SDFGI Probes,VoxelGI/SDFGI Buffer,Disable Mesh LOD,OmniLight3D Cluster,SpotLight3D Cluster,Decal Cluster,ReflectionProbe Cluster,Occlusion Culling Buffer,Motion Vectors,Internal Buffer,AreaLight3D Cluster,AreaLight3D Atlas"), "set_debug_draw", "get_debug_draw");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_hdr_2d"), "set_use_hdr_2d", "is_using_hdr_2d");

#ifndef SPATIAL_DISABLED
	ADD_GROUP("Scaling 3D", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "scaling_3d_mode", PROPERTY_HINT_ENUM, "Nearest (Fastest):5,Bilinear (Fastest):0,FSR 1.0 (Fast):1,FSR 2.2 (Slow):2,MetalFX (Spatial - Fast):3,MetalFX (Temporal - Slow):4"), "set_scaling_3d_mode", "get_scaling_3d_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "scaling_3d_scale", PROPERTY_HINT_RANGE, "0.1,2.0,0.0001"), "set_scaling_3d_scale", "get_scaling_3d_scale");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "scaling_3d_target_fps", PROPERTY_HINT_RANGE, "0,240,1,or_greater"), "set_scaling_3d_target_fps", "get_scaling_3d_target_fps");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "scaling_3d_min_scale", PROPERTY_HINT_RANGE, "0.1,1.0,0.01"), "set_scaling_3d_min_scale", "get_scaling_3d_min_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "texture_mipmap_bias", PROPERTY_HINT_RANGE, "-2,2,0.001"), "set_texture_mipmap_bias", "get_texture_mipmap_bias");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "anisotropic_filtering_level", PROPERTY_HINT_ENUM, String::utf8("Disabled (Fastest),2× (Faster),4× (Fast),8× (Average),16x (Slow)")), "set_anisotropic_filtering_level", "get_anisotropic_filtering_level");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fsr_sharpness", PROPERTY_HINT_RANGE, "0,2,0.01"), "set_fsr_sharpness", "get_fsr_sharpness");
	ADD_GROUP("Variable Rate Shading", "vrs_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "vrs_mode", PROPERTY_HINT_ENUM, "Disabled,Texture,XR"), "set_vrs_mode", "get_vrs_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "vrs_update_mode", PROPERTY_HINT_ENUM, "Disabled,Once,Always"), "set_vrs_update_mode", "get_vrs_update_mode");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "vrs_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_vrs_texture", "get_vrs_texture");
#endif
	ADD_GROUP("Canvas Items", "canvas_item_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "canvas_item_default_texture_filter", PROPERTY_HINT_ENUM, "Nearest,Linear,Linear Mipmap,Nearest Mipmap,Inherit"), "set_default_canvas_item_texture_filter", "get_default_canvas_item_texture_filter");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "canvas_item_default_texture_repeat", PROPERTY_HINT_ENUM, "Disabled,Enabled,Mirror,Inherit"), "set_default_canvas_item_texture_repeat", "get_default_canvas_item_texture_repeat");
	ADD_GROUP("Audio Listener", "audio_listener_");
#ifndef PLANAR_DISABLED
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "audio_listener_enable_2d"), "set_as_audio_listener_2d", "is_audio_listener_2d");
#endif // PLANAR_DISABLED
#ifndef SPATIAL_DISABLED
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "audio_listener_enable_3d"), "set_as_audio_listener_3d", "is_audio_listener_3d");
#endif // SPATIAL_DISABLED
#if !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)
	ADD_GROUP("Physics", "physics_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "physics_object_picking"), "set_physics_object_picking", "get_physics_object_picking");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "physics_object_picking_sort"), "set_physics_object_picking_sort", "get_physics_object_picking_sort");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "physics_object_picking_first_only"), "set_physics_object_picking_first_only", "get_physics_object_picking_first_only");
#endif // !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)
	ADD_GROUP("GUI", "gui_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "gui_disable_input"), "set_disable_input", "is_input_disabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "gui_snap_controls_to_pixels"), "set_snap_controls_to_pixels", "is_snap_controls_to_pixels_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "gui_embed_subwindows"), "set_embedding_subwindows", "is_embedding_subwindows");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "gui_drag_threshold"), "set_drag_threshold", "get_drag_threshold");
	ADD_GROUP("SDF", "sdf_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sdf_oversize", PROPERTY_HINT_ENUM, "100%,120%,150%,200%"), "set_sdf_oversize", "get_sdf_oversize");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sdf_scale", PROPERTY_HINT_ENUM, "100%,50%,25%"), "set_sdf_scale", "get_sdf_scale");
	ADD_GROUP("Positional Shadow Atlas", "positional_shadow_atlas_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "positional_shadow_atlas_size"), "set_positional_shadow_atlas_size", "get_positional_shadow_atlas_size");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "positional_shadow_atlas_16_bits"), "set_positional_shadow_atlas_16_bits", "get_positional_shadow_atlas_16_bits");
	ADD_PROPERTYI(PropertyInfo(Variant::INT, "positional_shadow_atlas_quad_0", PROPERTY_HINT_ENUM, "Disabled,1 Shadow,4 Shadows,16 Shadows,64 Shadows,256 Shadows,1024 Shadows"), "set_positional_shadow_atlas_quadrant_subdiv", "get_positional_shadow_atlas_quadrant_subdiv", 0);
	ADD_PROPERTYI(PropertyInfo(Variant::INT, "positional_shadow_atlas_quad_1", PROPERTY_HINT_ENUM, "Disabled,1 Shadow,4 Shadows,16 Shadows,64 Shadows,256 Shadows,1024 Shadows"), "set_positional_shadow_atlas_quadrant_subdiv", "get_positional_shadow_atlas_quadrant_subdiv", 1);
	ADD_PROPERTYI(PropertyInfo(Variant::INT, "positional_shadow_atlas_quad_2", PROPERTY_HINT_ENUM, "Disabled,1 Shadow,4 Shadows,16 Shadows,64 Shadows,256 Shadows,1024 Shadows"), "set_positional_shadow_atlas_quadrant_subdiv", "get_positional_shadow_atlas_quadrant_subdiv", 2);
	ADD_PROPERTYI(PropertyInfo(Variant::INT, "positional_shadow_atlas_quad_3", PROPERTY_HINT_ENUM, "Disabled,1 Shadow,4 Shadows,16 Shadows,64 Shadows,256 Shadows,1024 Shadows"), "set_positional_shadow_atlas_quadrant_subdiv", "get_positional_shadow_atlas_quadrant_subdiv", 3);
	ADD_PROPERTY(PropertyInfo(Variant::TRANSFORM2D, "canvas_transform", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_canvas_transform", "get_canvas_transform");
	ADD_PROPERTY(PropertyInfo(Variant::TRANSFORM2D, "global_canvas_transform", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_global_canvas_transform", "get_global_canvas_transform");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "canvas_cull_mask", PROPERTY_HINT_LAYERS_2D_RENDER), "set_canvas_cull_mask", "get_canvas_cull_mask");

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "oversampling"), "set_use_oversampling", "is_using_oversampling");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "oversampling_override", PROPERTY_HINT_RANGE, "0,16,0.0001,or_greater"), "set_oversampling_override", "get_oversampling_override");

	ADD_SIGNAL(MethodInfo("size_changed"));
	ADD_SIGNAL(MethodInfo("gui_focus_changed", PropertyInfo(Variant::OBJECT, "node", PROPERTY_HINT_RESOURCE_TYPE, Control::get_static_class_name())));

	BIND_ENUM_VALUE(SHADOW_ATLAS_QUADRANT_SUBDIV_DISABLED);
	BIND_ENUM_VALUE(SHADOW_ATLAS_QUADRANT_SUBDIV_1);
	BIND_ENUM_VALUE(SHADOW_ATLAS_QUADRANT_SUBDIV_4);
	BIND_ENUM_VALUE(SHADOW_ATLAS_QUADRANT_SUBDIV_16);
	BIND_ENUM_VALUE(SHADOW_ATLAS_QUADRANT_SUBDIV_64);
	BIND_ENUM_VALUE(SHADOW_ATLAS_QUADRANT_SUBDIV_256);
	BIND_ENUM_VALUE(SHADOW_ATLAS_QUADRANT_SUBDIV_1024);
	BIND_ENUM_VALUE(SHADOW_ATLAS_QUADRANT_SUBDIV_MAX);

	BIND_ENUM_VALUE(SCALING_3D_MODE_BILINEAR);
	BIND_ENUM_VALUE(SCALING_3D_MODE_FSR);
	BIND_ENUM_VALUE(SCALING_3D_MODE_FSR2);
	BIND_ENUM_VALUE(SCALING_3D_MODE_METALFX_SPATIAL);
	BIND_ENUM_VALUE(SCALING_3D_MODE_METALFX_TEMPORAL);
	BIND_ENUM_VALUE(SCALING_3D_MODE_NEAREST);
	BIND_ENUM_VALUE(SCALING_3D_MODE_MAX);

	BIND_ENUM_VALUE(MSAA_DISABLED);
	BIND_ENUM_VALUE(MSAA_2X);
	BIND_ENUM_VALUE(MSAA_4X);
	BIND_ENUM_VALUE(MSAA_8X);
	BIND_ENUM_VALUE(MSAA_MAX);

	BIND_ENUM_VALUE(ANISOTROPY_DISABLED);
	BIND_ENUM_VALUE(ANISOTROPY_2X);
	BIND_ENUM_VALUE(ANISOTROPY_4X);
	BIND_ENUM_VALUE(ANISOTROPY_8X);
	BIND_ENUM_VALUE(ANISOTROPY_16X);
	BIND_ENUM_VALUE(ANISOTROPY_MAX);

	BIND_ENUM_VALUE(SCREEN_SPACE_AA_DISABLED);
	BIND_ENUM_VALUE(SCREEN_SPACE_AA_FXAA);
	BIND_ENUM_VALUE(SCREEN_SPACE_AA_SMAA);
	BIND_ENUM_VALUE(SCREEN_SPACE_AA_MAX);

	BIND_ENUM_VALUE(RENDER_INFO_OBJECTS_IN_FRAME);
	BIND_ENUM_VALUE(RENDER_INFO_PRIMITIVES_IN_FRAME);
	BIND_ENUM_VALUE(RENDER_INFO_DRAW_CALLS_IN_FRAME);
	BIND_ENUM_VALUE(RENDER_INFO_MAX);

	BIND_ENUM_VALUE(RENDER_INFO_TYPE_VISIBLE);
	BIND_ENUM_VALUE(RENDER_INFO_TYPE_SHADOW);
	BIND_ENUM_VALUE(RENDER_INFO_TYPE_CANVAS);
	BIND_ENUM_VALUE(RENDER_INFO_TYPE_MAX);

	BIND_ENUM_VALUE(DEBUG_DRAW_DISABLED);
	BIND_ENUM_VALUE(DEBUG_DRAW_UNSHADED);
	BIND_ENUM_VALUE(DEBUG_DRAW_LIGHTING);
	BIND_ENUM_VALUE(DEBUG_DRAW_OVERDRAW);
	BIND_ENUM_VALUE(DEBUG_DRAW_WIREFRAME);
	BIND_ENUM_VALUE(DEBUG_DRAW_NORMAL_BUFFER);
	BIND_ENUM_VALUE(DEBUG_DRAW_VOXEL_GI_ALBEDO);
	BIND_ENUM_VALUE(DEBUG_DRAW_VOXEL_GI_LIGHTING);
	BIND_ENUM_VALUE(DEBUG_DRAW_VOXEL_GI_EMISSION);
	BIND_ENUM_VALUE(DEBUG_DRAW_SHADOW_ATLAS);
	BIND_ENUM_VALUE(DEBUG_DRAW_DIRECTIONAL_SHADOW_ATLAS);
	BIND_ENUM_VALUE(DEBUG_DRAW_SCENE_LUMINANCE);
	BIND_ENUM_VALUE(DEBUG_DRAW_SSAO);
	BIND_ENUM_VALUE(DEBUG_DRAW_SSIL);
	BIND_ENUM_VALUE(DEBUG_DRAW_PSSM_SPLITS);
	BIND_ENUM_VALUE(DEBUG_DRAW_DECAL_ATLAS);
	BIND_ENUM_VALUE(DEBUG_DRAW_SDFGI);
	BIND_ENUM_VALUE(DEBUG_DRAW_SDFGI_PROBES);
	BIND_ENUM_VALUE(DEBUG_DRAW_GI_BUFFER);
	BIND_ENUM_VALUE(DEBUG_DRAW_DISABLE_LOD);
	BIND_ENUM_VALUE(DEBUG_DRAW_CLUSTER_OMNI_LIGHTS);
	BIND_ENUM_VALUE(DEBUG_DRAW_CLUSTER_SPOT_LIGHTS);
	BIND_ENUM_VALUE(DEBUG_DRAW_CLUSTER_DECALS);
	BIND_ENUM_VALUE(DEBUG_DRAW_CLUSTER_REFLECTION_PROBES);
	BIND_ENUM_VALUE(DEBUG_DRAW_OCCLUDERS)
	BIND_ENUM_VALUE(DEBUG_DRAW_MOTION_VECTORS)
	BIND_ENUM_VALUE(DEBUG_DRAW_INTERNAL_BUFFER);
	BIND_ENUM_VALUE(DEBUG_DRAW_CLUSTER_AREA_LIGHTS);
	BIND_ENUM_VALUE(DEBUG_DRAW_AREA_LIGHT_ATLAS);

	BIND_ENUM_VALUE(DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_NEAREST);
	BIND_ENUM_VALUE(DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_LINEAR);
	BIND_ENUM_VALUE(DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS);
	BIND_ENUM_VALUE(DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS);
	BIND_ENUM_VALUE(DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_PARENT_NODE);
	BIND_ENUM_VALUE(DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_MAX);

	BIND_ENUM_VALUE(DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	BIND_ENUM_VALUE(DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_ENABLED);
	BIND_ENUM_VALUE(DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_MIRROR);
	BIND_ENUM_VALUE(DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_PARENT_NODE);
	BIND_ENUM_VALUE(DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_MAX);

	BIND_ENUM_VALUE(SDF_OVERSIZE_100_PERCENT);
	BIND_ENUM_VALUE(SDF_OVERSIZE_120_PERCENT);
	BIND_ENUM_VALUE(SDF_OVERSIZE_150_PERCENT);
	BIND_ENUM_VALUE(SDF_OVERSIZE_200_PERCENT);
	BIND_ENUM_VALUE(SDF_OVERSIZE_MAX);

	BIND_ENUM_VALUE(SDF_SCALE_100_PERCENT);
	BIND_ENUM_VALUE(SDF_SCALE_50_PERCENT);
	BIND_ENUM_VALUE(SDF_SCALE_25_PERCENT);
	BIND_ENUM_VALUE(SDF_SCALE_MAX);

	BIND_ENUM_VALUE(VRS_DISABLED);
	BIND_ENUM_VALUE(VRS_TEXTURE);
	BIND_ENUM_VALUE(VRS_XR);
	BIND_ENUM_VALUE(VRS_MAX);

	BIND_ENUM_VALUE(VRS_UPDATE_DISABLED);
	BIND_ENUM_VALUE(VRS_UPDATE_ONCE);
	BIND_ENUM_VALUE(VRS_UPDATE_ALWAYS);
	BIND_ENUM_VALUE(VRS_UPDATE_MAX);
}

void Viewport::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (vrs_mode != VRS_TEXTURE && (in_property.name == "vrs_texture")) {
		in_property.usage = PROPERTY_USAGE_NO_EDITOR;
	} else if (vrs_mode == VRS_DISABLED && (in_property.name == "vrs_update_mode")) {
		in_property.usage = PROPERTY_USAGE_NO_EDITOR;
	}
}

void Viewport::_init_default_texture() {
	default_texture.instantiate();
	default_texture->vp = this;
	viewport_textures.insert(default_texture.ptr());
	default_texture->proxy = RS::get_singleton()->texture_proxy_create(texture_rid);
}

void Viewport::_init_shadow_atlas() {
	set_positional_shadow_atlas_size(positional_shadow_atlas_size);
	for (int i = 0; i < 4; i++) {
		positional_shadow_atlas_quadrant_subdiv[i] = SHADOW_ATLAS_QUADRANT_SUBDIV_MAX;
	}
	// Two coarse quadrants for near lights and finer ones for the rest.
	set_positional_shadow_atlas_quadrant_subdiv(0, SHADOW_ATLAS_QUADRANT_SUBDIV_4);
	set_positional_shadow_atlas_quadrant_subdiv(1, SHADOW_ATLAS_QUADRANT_SUBDIV_4);
	set_positional_shadow_atlas_quadrant_subdiv(2, SHADOW_ATLAS_QUADRANT_SUBDIV_16);
	set_positional_shadow_atlas_quadrant_subdiv(3, SHADOW_ATLAS_QUADRANT_SUBDIV_64);
}

// Each viewport has input groups of its own, so input stays inside it.
void Viewport::_init_input_group_names() {
	const String id = itos(get_instance_id());
	input_group = "_vp_input" + id;
	unhandled_input_group = "_vp_unhandled_input" + id;
	shortcut_input_group = "_vp_shortcut_input" + id;
	unhandled_key_input_group = "_vp_unhandled_key_input" + id;
}

void Viewport::_apply_project_scaling_settings() {
#ifndef SPATIAL_DISABLED
	set_scaling_3d_mode((Viewport::Scaling3DMode)(int)GET_PROJECT_SETTING("rendering/scaling_spatial/mode"));
	set_scaling_3d_scale(GET_PROJECT_SETTING("rendering/scaling_spatial/scale"));
	set_fsr_sharpness((float)GET_PROJECT_SETTING("rendering/scaling_spatial/fsr_sharpness"));
	set_texture_mipmap_bias((float)GET_PROJECT_SETTING("rendering/textures/default_filters/texture_mipmap_bias"));
	set_anisotropic_filtering_level((Viewport::AnisotropicFiltering)(int)GET_PROJECT_SETTING("rendering/textures/default_filters/anisotropic_filtering_level"));
#endif // SPATIAL_DISABLED
}

Viewport::Viewport() {
	world_2d.instantiate();
	world_2d->register_viewport(this);

	viewport = RenderingSystem::get_singleton()->viewport_create();
	texture_rid = RenderingSystem::get_singleton()->viewport_get_texture(viewport);
	_init_default_texture();

	// The null layer stands for the viewport's own canvas when picking.
	canvas_layers.insert(nullptr);

	_init_shadow_atlas();
	set_mesh_lod_threshold(mesh_lod_threshold);
	_init_input_group_names();
	gui.tooltip_delay = GET_PROJECT_SETTING("gui/timers/tooltip_delay_sec");
	_apply_project_scaling_settings();
	set_sdf_oversize(sdf_oversize);

	// A viewport usually sits in a control, and controls turn interpolation off.
	// Turning it back on gives the scene inside its own state.
	set_physics_interpolation_mode(Entity::PHYSICS_INTERPOLATION_MODE_ON);

	ProjectSettings::get_singleton()->connect("settings_changed", member_callable(this, &Viewport::_on_settings_changed));
}

Viewport::~Viewport() {
	// Erase itself from viewport textures.
	for (ViewportTexture *E : viewport_textures) {
		E->vp = nullptr;
	}
	if (world_2d.is_valid()) {
		world_2d->remove_viewport(this);
	}
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RenderingSystem::get_singleton()->free_rid(viewport);
}

/////////////////////////////////

void SubViewport::set_size(const Size2i &in_size_arg) {
	ERR_MAIN_THREAD_GUARD;
	_internal_set_size(in_size_arg, _get_view_count());
}

void SubViewport::set_size_force(const Size2i &in_size_arg) {
	ERR_MAIN_THREAD_GUARD;
	// Use only for setting the size from the parent SubViewportContainer with enabled stretch mode.
	// Don't expose function to scripting.
	_internal_set_size(in_size_arg, _get_view_count(), true);
}

void SubViewport::_internal_set_size(const Size2i &in_size_arg, const int in_view_count, bool in_force) {
	SubViewportContainer *c = Object::cast_to<SubViewportContainer>(get_parent());
	if (!in_force && c && c->is_stretch_enabled()) {
#ifdef DEBUG_ENABLED
		PRINT_WARNING("Can't change the size of a `SubViewport` with a `SubViewportContainer` parent that has `stretch` enabled. Set `SubViewportContainer.stretch` to `false` to allow changing the size manually.");
#endif // DEBUG_ENABLED
		return;
	}

	_set_size(in_size_arg, in_view_count, _get_size_2d_override(), true);

	if (c) {
		c->update_minimum_size();
		c->queue_redraw();
	}
}

Size2i SubViewport::get_size() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	return _get_size();
}

void SubViewport::set_view_count(const int in_view_count) {
	ERR_MAIN_THREAD_GUARD;

	// Q: add `, _get_size_2d_override(), true` ?
	_internal_set_size(_get_size(), in_view_count);
}

int SubViewport::get_view_count() const {
	ERR_READ_THREAD_GUARD_V(1);

	return _get_view_count();
}

void SubViewport::set_size_2d_override(const Size2i &in_size_arg) {
	ERR_MAIN_THREAD_GUARD;
	_set_size(_get_size(), _get_view_count(), in_size_arg, true);
}

Size2i SubViewport::get_size_2d_override() const {
	ERR_READ_THREAD_GUARD_V(Size2i());
	// Rounding will cause offset issues with the
	// exact positioning of subwindows, but changing the
	// type of size_2d_override would break compatibility.
	return Size2i((_get_size_2d_override() + Size2(0.5, 0.5)).floor());
}

void SubViewport::set_size_2d_override_stretch(bool in_enable) {
	ERR_MAIN_THREAD_GUARD;
	if (in_enable == size_2d_override_stretch) {
		return;
	}

	size_2d_override_stretch = in_enable;
	_set_size(_get_size(), _get_view_count(), _get_size_2d_override(), true);
}

bool SubViewport::is_size_2d_override_stretch_enabled() const {
	ERR_READ_THREAD_GUARD_V(false);
	return size_2d_override_stretch;
}

void SubViewport::set_update_mode(UpdateMode in_mode) {
	ERR_MAIN_THREAD_GUARD;
	update_mode = in_mode;
	RS::get_singleton()->viewport_set_update_mode(get_viewport_rid(), RenderingSystemEnums::ViewportUpdateMode(in_mode));
}

SubViewport::UpdateMode SubViewport::get_update_mode() const {
	ERR_READ_THREAD_GUARD_V(UPDATE_DISABLED);
	return update_mode;
}

void SubViewport::set_clear_mode(ClearMode in_mode) {
	ERR_MAIN_THREAD_GUARD;
	clear_mode = in_mode;
	RS::get_singleton()->viewport_set_clear_mode(get_viewport_rid(), RenderingSystemEnums::ViewportClearMode(in_mode));
}

SubViewport::ClearMode SubViewport::get_clear_mode() const {
	ERR_READ_THREAD_GUARD_V(CLEAR_MODE_ALWAYS);
	return clear_mode;
}

DisplaySystemEnums::WindowID SubViewport::get_window_id() const {
	ERR_READ_THREAD_GUARD_V(DisplaySystemEnums::INVALID_WINDOW_ID);
	return DisplaySystemEnums::INVALID_WINDOW_ID;
}

Transform2D SubViewport::get_screen_transform_internal(bool in_absolute_position) const {
	ERR_READ_THREAD_GUARD_V(Transform2D());
	Transform2D container_transform;
	SubViewportContainer *c = Object::cast_to<SubViewportContainer>(get_parent());
	if (c) {
		if (c->is_stretch_enabled()) {
			container_transform.scale(Vector2(c->get_stretch_shrink(), c->get_stretch_shrink()));
		}
		container_transform = c->get_viewport()->get_screen_transform_internal(in_absolute_position) * c->get_global_transform_with_canvas() * container_transform;
	} else {
		PRINT_WARNING_ONCE("SubViewport is not a child of a SubViewportContainer. get_screen_transform doesn't return the actual screen position.");
	}
	return container_transform * get_final_transform();
}

Transform2D SubViewport::get_popup_base_transform() const {
	ERR_READ_THREAD_GUARD_V(Transform2D());
	if (is_embedding_subwindows()) {
		return Transform2D();
	}
	const SubViewportContainer *container = Object::cast_to<SubViewportContainer>(get_parent());
	if (!container) {
		return get_final_transform();
	}
	Transform2D shrink;
	if (container->is_stretch_enabled()) {
		shrink.scale(Vector2(container->get_stretch_shrink(), container->get_stretch_shrink()));
	}
	return container->get_screen_transform() * shrink * get_final_transform();
}

Viewport *SubViewport::get_section_root_viewport() const {
	if (Object::cast_to<SubViewportContainer>(get_parent()) && get_parent()->get_viewport()) {
		return get_parent()->get_viewport()->get_section_root_viewport();
	}
	SubViewport *vp = const_cast<SubViewport *>(this);
	return vp;
}

bool SubViewport::is_attached_in_viewport() const {
	return Object::cast_to<SubViewportContainer>(get_parent());
}

void SubViewport::_notification(int in_what) {
	ERR_MAIN_THREAD_GUARD;
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			RS::get_singleton()->viewport_set_active(get_viewport_rid(), true);

			SubViewportContainer *parent_svc = Object::cast_to<SubViewportContainer>(get_parent());
			if (parent_svc) {
				parent_svc->recalc_force_viewport_sizes();
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			RS::get_singleton()->viewport_set_active(get_viewport_rid(), false);
		} break;
	}
}

void SubViewport::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_size", "size"), &SubViewport::set_size);
	ClassRegistry::bind_method(D_METHOD("get_size"), &SubViewport::get_size);

	ClassRegistry::bind_method(D_METHOD("set_size_2d_override", "size"), &SubViewport::set_size_2d_override);
	ClassRegistry::bind_method(D_METHOD("get_size_2d_override"), &SubViewport::get_size_2d_override);

	ClassRegistry::bind_method(D_METHOD("set_size_2d_override_stretch", "enable"), &SubViewport::set_size_2d_override_stretch);
	ClassRegistry::bind_method(D_METHOD("is_size_2d_override_stretch_enabled"), &SubViewport::is_size_2d_override_stretch_enabled);

	ClassRegistry::bind_method(D_METHOD("set_view_count", "view_count"), &SubViewport::set_view_count);
	ClassRegistry::bind_method(D_METHOD("get_view_count"), &SubViewport::get_view_count);

	ClassRegistry::bind_method(D_METHOD("set_update_mode", "mode"), &SubViewport::set_update_mode);
	ClassRegistry::bind_method(D_METHOD("get_update_mode"), &SubViewport::get_update_mode);

	ClassRegistry::bind_method(D_METHOD("set_clear_mode", "mode"), &SubViewport::set_clear_mode);
	ClassRegistry::bind_method(D_METHOD("get_clear_mode"), &SubViewport::get_clear_mode);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "size", PROPERTY_HINT_NONE, "suffix:px"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "size_2d_override", PROPERTY_HINT_NONE, "suffix:px"), "set_size_2d_override", "get_size_2d_override");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "size_2d_override_stretch"), "set_size_2d_override_stretch", "is_size_2d_override_stretch_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "view_count"), "set_view_count", "get_view_count");
	ADD_GROUP("Render Target", "render_target_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "render_target_clear_mode", PROPERTY_HINT_ENUM, "Always,Never,Next Frame"), "set_clear_mode", "get_clear_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "render_target_update_mode", PROPERTY_HINT_ENUM, "Disabled,Once,When Visible,When Parent Visible,Always"), "set_update_mode", "get_update_mode");

	BIND_ENUM_VALUE(CLEAR_MODE_ALWAYS);
	BIND_ENUM_VALUE(CLEAR_MODE_NEVER);
	BIND_ENUM_VALUE(CLEAR_MODE_ONCE);

	BIND_ENUM_VALUE(UPDATE_DISABLED);
	BIND_ENUM_VALUE(UPDATE_ONCE);
	BIND_ENUM_VALUE(UPDATE_WHEN_VISIBLE);
	BIND_ENUM_VALUE(UPDATE_WHEN_PARENT_VISIBLE);
	BIND_ENUM_VALUE(UPDATE_ALWAYS);
}

// Marks the sizes the editor must not change, since something else sets them.
void SubViewport::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const bool is_size = in_property.name == "size";
#ifndef XR_DISABLED
	// The headset sets all of these.
	if (is_using_xr() && (is_size || in_property.name == "size_2d_override" || in_property.name == "size_2d_override_stretch" || in_property.name == "view_count")) {
		in_property.usage = PROPERTY_USAGE_NONE;
		return;
	}
#endif // XR_DISABLED
	if (is_size) {
		// A stretching container sets the size.
		const SubViewportContainer *container = Object::cast_to<SubViewportContainer>(get_parent());
		const bool stretched = container && container->is_stretch_enabled();
		in_property.usage = stretched ? PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_READ_ONLY : PROPERTY_USAGE_DEFAULT;
	}
}

SubViewport::SubViewport() {
	RS::get_singleton()->viewport_set_size(get_viewport_rid(), get_size().width, get_size().height, get_view_count());
}

/////////////////////////////////

#if DEBUG_ENABLED
template <class T>
bool Viewport::CameraOverride<T>::is_enabled() const {
	return enabled;
}

template <class T>
void Viewport::CameraOverride<T>::enable(Viewport *in_viewport, const T *in_current_camera) {
	if (enabled) {
		return;
	}

	T *override_camera = heap_new(T);
	override_camera->set_name(vformat("Override%s", T ::get_static_class_name()));
	in_viewport->add_child(override_camera, false, Entity::INTERNAL_MODE_BACK);

	override_camera->make_current();
	set_overridden_camera(in_current_camera);

	// Call to make the override camera current must happen before we enable the override to prevent the override mechanism from kicking in.
	enabled = true;
}

template <class T>
void Viewport::CameraOverride<T>::disable(T *in_current_camera) {
	if (!enabled) {
		return;
	}

	// Call to make the overridden camera current must happen after we disable the override to prevent the override mechanism from kicking in.
	enabled = false;

	T *overridden_camera = get_overridden_camera();
	if (overridden_camera) {
		overridden_camera->make_current();
	} else {
		in_current_camera->clear_current();
	}

	in_current_camera->queue_destroy();
	overridden_camera_id = ObjectID();
}

template <class T>
void Viewport::CameraOverride<T>::set_overridden_camera(const T *in_camera) {
	overridden_camera_id = in_camera ? in_camera->get_instance_id() : ObjectID();
}

template <class T>
T *Viewport::CameraOverride<T>::get_overridden_camera() const {
	return ObjectRegistry::get_instance<T>(overridden_camera_id);
}

// Explicit template instantiation to allow template definitions inside cpp file
// and prevent instantiation using other than the desired camera types.
#ifndef PLANAR_DISABLED
template class Viewport::CameraOverride<Camera2D>;
#endif // PLANAR_DISABLED
#ifndef SPATIAL_DISABLED
template class Viewport::CameraOverride<Camera3D>;
#endif // SPATIAL_DISABLED
#endif // DEBUG_ENABLED
