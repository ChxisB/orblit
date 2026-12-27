/**************************************************************************/
/*  editor_node_project_settings.cpp                                      */

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/string/translation_system.h"
#include "core/version.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/import/resource_importer_streamed_texture.h"
#include "editor/import/resource_importer_texture.h"
#include "editor/settings/editor_settings.h"
#include "scene/stage/stage.h"
#include "scene/stage/viewport.h"
#include "scene/ui/menu_button.h"
#include "systems/display/display_system.h"
#include "systems/navigation_planar/navigation_system_planar.h"
#include "systems/navigation_spatial/navigation_system_spatial.h"
#include "systems/rendering/rendering_system.h"

namespace {

Variant project_setting(const char *in_name) {
	return GET_PROJECT_SETTING(in_name);
}

template <typename EnumType>
EnumType project_enum(const char *in_name) {
	return EnumType(int(project_setting(in_name)));
}

bool project_setting_changed(const char *in_name) {
	return ProjectSettings::get_singleton()->check_changed_settings_in_group(in_name);
}

void apply_canvas_texture_defaults(SubViewport *in_root) {
	const int filter = project_setting("rendering/textures/canvas_textures/default_texture_filter");
	if (filter != in_root->get_default_canvas_item_texture_filter()) {
		in_root->set_default_canvas_item_texture_filter(Viewport::DefaultCanvasItemTextureFilter(filter));
	}
	const int repeat = project_setting("rendering/textures/canvas_textures/default_texture_repeat");
	if (repeat != in_root->get_default_canvas_item_texture_repeat()) {
		in_root->set_default_canvas_item_texture_repeat(Viewport::DefaultCanvasItemTextureRepeat(repeat));
	}
}

void apply_fallback_locale(SubViewport *in_root) {
	TranslationSystem *translations = TranslationSystem::get_singleton();
	const String locale = project_setting("internationalization/locale/fallback");
	if (locale == translations->get_fallback_locale()) {
		return;
	}
	translations->set_fallback_locale(locale);
	const Ref<TranslationDomain> domain = translations->get_main_domain();
	if (!domain->is_enabled()) {
		domain->set_locale_override(locale);
	}
	in_root->propagate_notification(Control::NOTIFICATION_LAYOUT_DIRECTION_CHANGED);
}

// Screen space effects take the same six values: quality, half size, adaptive target, blur passes and fade range.
void apply_ambient_occlusion_and_lighting() {
	RenderingSystem *rs = RS::get_singleton();
	rs->environment_set_ssao_quality(project_enum<RenderingSystemEnums::EnvironmentSSAOQuality>("rendering/environment/ssao/quality"),
			project_setting("rendering/environment/ssao/half_size"), project_setting("rendering/environment/ssao/adaptive_target"),
			project_setting("rendering/environment/ssao/blur_passes"), project_setting("rendering/environment/ssao/fadeout_from"),
			project_setting("rendering/environment/ssao/fadeout_to"));
	rs->environment_set_ssil_quality(project_enum<RenderingSystemEnums::EnvironmentSSILQuality>("rendering/environment/ssil/quality"),
			project_setting("rendering/environment/ssil/half_size"), project_setting("rendering/environment/ssil/adaptive_target"),
			project_setting("rendering/environment/ssil/blur_passes"), project_setting("rendering/environment/ssil/fadeout_from"),
			project_setting("rendering/environment/ssil/fadeout_to"));
	rs->screen_space_roughness_limiter_set_active(project_setting("rendering/anti_aliasing/screen_space_roughness_limiter/enabled"),
			project_setting("rendering/anti_aliasing/screen_space_roughness_limiter/amount"),
			project_setting("rendering/anti_aliasing/screen_space_roughness_limiter/limit"));
	rs->environment_glow_set_use_bicubic_upscale(int(project_setting("rendering/environment/glow/upscale_mode")) > 0);
	rs->environment_set_ssr_half_size(project_setting("rendering/environment/screen_space_reflection/half_size"));
}

void apply_scattering_and_fog() {
	RenderingSystem *rs = RS::get_singleton();
	rs->sub_surface_scattering_set_quality(project_enum<RenderingSystemEnums::SubSurfaceScatteringQuality>("rendering/environment/subsurface_scattering/subsurface_scattering_quality"));
	rs->sub_surface_scattering_set_scale(project_setting("rendering/environment/subsurface_scattering/subsurface_scattering_scale"),
			project_setting("rendering/environment/subsurface_scattering/subsurface_scattering_depth_scale"));
	rs->environment_set_volumetric_fog_volume_size(project_setting("rendering/environment/volumetric_fog/volume_size"),
			project_setting("rendering/environment/volumetric_fog/volume_depth"));
	rs->environment_set_volumetric_fog_filter_active(bool(project_setting("rendering/environment/volumetric_fog/use_filter")));
}

void apply_shadow_and_gi_quality() {
	RenderingSystem *rs = RS::get_singleton();
	rs->directional_shadow_atlas_set_size(project_setting("rendering/lights_and_shadows/directional_shadow/size"),
			project_setting("rendering/lights_and_shadows/directional_shadow/16_bits"));
	rs->positional_soft_shadow_filter_set_quality(project_enum<RenderingSystemEnums::ShadowQuality>("rendering/lights_and_shadows/positional_shadow/soft_shadow_filter_quality"));
	rs->directional_soft_shadow_filter_set_quality(project_enum<RenderingSystemEnums::ShadowQuality>("rendering/lights_and_shadows/directional_shadow/soft_shadow_filter_quality"));
	rs->lightmap_set_probe_capture_update_speed(project_setting("rendering/lightmapping/probe_capture/update_speed"));
	rs->environment_set_sdfgi_frames_to_converge(project_enum<RenderingSystemEnums::EnvironmentSDFGIFramesToConverge>("rendering/global_illumination/sdfgi/frames_to_converge"));
	rs->environment_set_sdfgi_ray_count(project_enum<RenderingSystemEnums::EnvironmentSDFGIRayCount>("rendering/global_illumination/sdfgi/probe_ray_count"));
	rs->voxel_gi_set_quality(project_enum<RenderingSystemEnums::VoxelGIQuality>("rendering/global_illumination/voxel_gi/quality"));
	rs->gi_set_use_half_resolution(project_setting("rendering/global_illumination/gi/use_half_resolution"));
}

void apply_texture_filters() {
	RenderingSystem *rs = RS::get_singleton();
	rs->decals_set_filter(project_enum<RenderingSystemEnums::DecalFilter>("rendering/textures/decals/filter"));
	rs->light_projectors_set_filter(project_enum<RenderingSystemEnums::LightProjectorFilter>("rendering/textures/light_projectors/filter"));
	rs->lightmaps_set_bicubic_filter(project_setting("rendering/lightmapping/lightmap_gi/use_bicubic_filter"));
	rs->material_set_use_debanding(project_setting("rendering/anti_aliasing/quality/use_debanding"));
}

void apply_rendering_settings() {
	RenderingSystem *rs = RS::get_singleton();
	rs->camera_attributes_set_dof_blur_bokeh_shape(project_enum<RenderingSystemEnums::DOFBokehShape>("rendering/camera/depth_of_field/depth_of_field_bokeh_shape"));
	rs->camera_attributes_set_dof_blur_quality(project_enum<RenderingSystemEnums::DOFBlurQuality>("rendering/camera/depth_of_field/depth_of_field_bokeh_quality"),
			project_setting("rendering/camera/depth_of_field/depth_of_field_use_jitter"));
	rs->canvas_set_shadow_texture_size(project_setting("rendering/planar/shadow_atlas/size"));
	apply_ambient_occlusion_and_lighting();
	apply_scattering_and_fog();
	apply_shadow_and_gi_quality();
}

constexpr int PROJECT_NAME_SHOWN = 24;

void apply_planar_viewport_settings(SubViewport *in_root) {
	in_root->set_snap_2d_transforms_to_pixel(project_setting("rendering/planar/snap/snap_2d_transforms_to_pixel"));
	in_root->set_snap_2d_vertices_to_pixel(project_setting("rendering/planar/snap/snap_2d_vertices_to_pixel"));
	in_root->set_sdf_oversize(project_enum<Viewport::SDFOversize>("rendering/planar/sdf/oversize"));
	in_root->set_sdf_scale(project_enum<Viewport::SDFScale>("rendering/planar/sdf/scale"));
	in_root->set_msaa_2d(project_enum<Viewport::MSAA>("rendering/anti_aliasing/quality/msaa_planar"));
	in_root->set_mesh_lod_threshold(project_setting("rendering/mesh_lod/lod_change/threshold_pixels"));
}

// Planar content has no sub viewport of its own, so the editor window viewport takes the setting as well.
void apply_debanding_and_hdr(SubViewport *in_root, Viewport *in_window_viewport) {
	const bool debanding = project_setting("rendering/anti_aliasing/quality/use_debanding");
	in_root->set_use_debanding(debanding);
	in_window_viewport->set_use_debanding(debanding);

	const bool hdr_requested = project_setting("display/window/hdr/request_hdr_output");
	DisplaySystem::get_singleton()->window_request_hdr_output(hdr_requested);

	const bool hdr_planar = project_setting("rendering/viewport/hdr_planar");
	in_root->set_use_hdr_2d(hdr_planar || hdr_requested);
	in_window_viewport->set_use_hdr_2d(hdr_planar || hdr_requested);
	if (hdr_requested && !hdr_planar) {
		PRINT_EDITOR_WARNING("HDR 2D was automatically enabled because HDR output was requested in project settings. To avoid this warning, enable rendering/viewport/hdr_planar in the Project Settings.");
	}
}

// Viewports that were freed since the last change drop out of the list.
void update_tracked_hdr_viewports(LocalVector<ObjectID> &io_viewports) {
	if (!project_setting_changed("display/window/hdr/request_hdr_output") && !project_setting_changed("rendering/viewport/hdr_planar")) {
		return;
	}
	const bool use_hdr = bool(project_setting("display/window/hdr/request_hdr_output")) || bool(project_setting("rendering/viewport/hdr_planar"));
	LocalVector<ObjectID> alive;
	for (const ObjectID &id : io_viewports) {
		if (Viewport *viewport = ObjectRegistry::get_instance<Viewport>(id)) {
			viewport->set_use_hdr_2d(use_hdr);
			alive.push_back(id);
		}
	}
	io_viewports = alive;
}

#ifdef DEBUG_ENABLED
template <typename Navigation>
void apply_navigation_debug_colors(Navigation *in_navigation, const String &in_group) {
	const auto read = [&](const char *in_key) { return GET_PROJECT_SETTING(in_group + in_key); };
	in_navigation->set_debug_navigation_edge_connection_color(read("edge_connection_color"));
	in_navigation->set_debug_navigation_geometry_edge_color(read("geometry_edge_color"));
	in_navigation->set_debug_navigation_geometry_face_color(read("geometry_face_color"));
	in_navigation->set_debug_navigation_geometry_edge_disabled_color(read("geometry_edge_disabled_color"));
	in_navigation->set_debug_navigation_geometry_face_disabled_color(read("geometry_face_disabled_color"));
	in_navigation->set_debug_navigation_enable_edge_connections(read("enable_edge_connections"));
	in_navigation->set_debug_navigation_enable_edge_lines(read("enable_edge_lines"));
	in_navigation->set_debug_navigation_enable_geometry_face_random_color(read("enable_geometry_face_random_color"));
}

void apply_navigation_debug_settings() {
	const String planar = "debug/shapes/navigation/planar/";
	const String spatial = "debug/shapes/navigation/spatial/";
	apply_navigation_debug_colors(NavigationSystem2D::get_singleton(), planar);
	apply_navigation_debug_colors(NavigationSystem3D::get_singleton(), spatial);
	NavigationSystem3D *navigation = NavigationSystem3D::get_singleton();
	navigation->set_debug_navigation_enable_edge_connections_xray(GET_PROJECT_SETTING(spatial + "enable_edge_connections_xray"));
	navigation->set_debug_navigation_enable_edge_lines_xray(GET_PROJECT_SETTING(spatial + "enable_edge_lines_xray"));
}
#endif // DEBUG_ENABLED

} //namespace

void EditorNode::_update_title() {
	const String configured_name = GET_PROJECT_SETTING("application/config/name");
	const String project_name = configured_name.is_empty() ? TTR("Unnamed Project") : configured_name;
	if (project_button) {
		// A long project name must not squeeze the scene tabs out.
		const bool is_long = project_name.length() > PROJECT_NAME_SHOWN;
		project_button->set_text(is_long ? project_name.left(PROJECT_NAME_SHOWN - 1) + U"…" : project_name);
		project_button->set_tooltip_text(project_name);
	}
	String title = project_name;

	// The scene goes before the project name, and the unsaved mark goes first, so both show in a crowded task bar.
	const Entity *edited_root = editor_data.get_edited_scene_root();
	if (edited_root && !edited_root->get_scene_file_path().is_empty()) {
		title = vformat("%s - %s", edited_root->get_scene_file_path().get_file(), title);
	}
	if (unsaved_cache) {
		title = vformat("(*) %s", title);
	}
	DisplaySystem::get_singleton()->window_set_title(title + " - " + ORBLIT_VERSION_NAME);
}

void EditorNode::_update_unsaved_cache() {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	const bool is_unsaved = history->is_history_unsaved(EditorUndoRedoManager::GLOBAL_HISTORY) ||
			history->is_history_unsaved(editor_data.get_current_edited_scene_history_id());
	if (is_unsaved == unsaved_cache) {
		return;
	}
	unsaved_cache = is_unsaved;
	_update_title();
}

void EditorNode::_update_vsync_mode() {
	const int mode = GET_EDITOR_SETTING("interface/editor/display/vsync_mode");
	DisplaySystem::get_singleton()->window_set_vsync_mode(DisplaySystemEnums::VSyncMode(mode));
}

void EditorNode::_update_from_settings() {
	if (!is_inside_stage()) {
		return;
	}
	_update_title();

	apply_canvas_texture_defaults(scene_root);
	apply_fallback_locale(scene_root);
	apply_rendering_settings();
	apply_planar_viewport_settings(scene_root);
	apply_debanding_and_hdr(scene_root, get_viewport());
	apply_texture_filters();

	Stage *stage = get_stage();
	stage->set_debug_collisions_color(project_setting("debug/shapes/collision/shape_color"));
	stage->set_debug_collision_contact_color(project_setting("debug/shapes/collision/contact_color"));

	update_tracked_hdr_viewports(hdr_viewports);

	ResourceImporterTexture::get_singleton()->update_imports();
	ResourceImporterStreamedTexture::get_singleton()->update_imports();
	_update_translations();

#ifdef DEBUG_ENABLED
	apply_navigation_debug_settings();
#endif
}

void EditorNode::_update_translations() {
	TranslationSystem *translations = TranslationSystem::get_singleton();
	const Ref<TranslationDomain> main = translations->get_main_domain();
	translations->load_project_translations(main);
	if (!main->is_enabled()) {
		return;
	}

	const String preview_locale = main->get_locale_override();
	if (!main->has_translation_for_locale(preview_locale, true)) {
		// The translations of the preview locale are gone.
		main->set_enabled(false);
		main->set_locale_override(String());
		_translation_resources_changed();
	} else if (main->find_translations(preview_locale, false) != tracked_translations) {
		_translation_resources_changed();
	}
}

void EditorNode::_translation_resources_changed() {
	for (const Ref<Translation> &tracked : tracked_translations) {
		tracked->disconnect_changed(member_callable(this, &EditorNode::_queue_translation_notification));
	}
	tracked_translations.clear();

	const Ref<TranslationDomain> main = TranslationSystem::get_singleton()->get_main_domain();
	if (main->is_enabled()) {
		tracked_translations = main->find_translations(main->get_locale_override(), false);
		for (const Ref<Translation> &tracked : tracked_translations) {
			tracked->connect_changed(member_callable(this, &EditorNode::_queue_translation_notification));
		}
	}

	_queue_translation_notification();
	emit_signal(CACHED_NAME("preview_locale_changed"));
}

void EditorNode::_queue_translation_notification() {
	if (pending_translation_notification) {
		return;
	}
	pending_translation_notification = true;
	member_callable(this, &EditorNode::_propagate_translation_notification).call_deferred();
}

void EditorNode::_propagate_translation_notification() {
	pending_translation_notification = false;
	scene_root->propagate_notification(NOTIFICATION_TRANSLATION_CHANGED);
}

void EditorNode::_queue_resource_counter_changed() {
	if (resource_counter_queued) {
		return;
	}
	resource_counter_queued = true;
	member_callable(this, &EditorNode::_emit_resource_counter_changed).call_deferred();
}

void EditorNode::_emit_resource_counter_changed() {
	resource_counter_queued = false;
	emit_signal(CACHED_NAME("resource_counter_changed"));
}
