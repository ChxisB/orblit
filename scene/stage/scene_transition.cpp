/**************************************************************************/
/*  scene_transition.cpp                                                  */

#include "scene_transition.h"

#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "scene/resources/material.h"
#include "scene/resources/prefab.h"
#include "scene/resources/shader.h"
#include "scene/resources/texture.h"
#include "scene/stage/scene_transition_shader.h"
#include "scene/stage/stage.h"
#include "scene/ui/color_rect.h"

namespace {
constexpr int COVER_LAYER = 100;
constexpr const char *SCENE_TYPE = "Prefab";

// How much of a run has passed, from 0 to 1. A run with no length is already over.
// MSVC reports a divide by 0 here after inlining a duration it cannot see is positive.
ORBLIT_MSVC_WARNING_PUSH_AND_IGNORE(4723)
float run_progress(float in_elapsed, float in_duration) {
	return in_duration <= 0.0f ? 1.0f : CLAMP(in_elapsed / in_duration, 0.0f, 1.0f);
}
ORBLIT_MSVC_WARNING_POP
} // namespace

SceneTransition::SceneTransition() {
	set_layer(COVER_LAYER);
	// A game pauses on a menu or while it loads, and the cover must still close and open.
	set_run_mode(RUN_MODE_ALWAYS);
	// The cover blocks input while it hides the screen, which is the whole time the layer is visible.
	rect = heap_new(ColorRect);
	rect->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	add_child(rect, false, INTERNAL_MODE_FRONT);
	_show_cover();
	set_visible(false);
}

void SceneTransition::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_EXIT_STAGE: {
			// The loader keeps a request, and the scene it loaded, until it is collected. This waits for the worker.
			if (phase == PHASE_COVERING || phase == PHASE_LOADING) {
				ResourceLoader::load_threaded_get(target);
			}
			// A node that leaves mid-run would otherwise keep a cover that nothing steps.
			phase = PHASE_IDLE;
			cover = 0.0f;
			set_frame_enabled(false);
			set_visible(false);
		} break;

		case NOTIFICATION_FRAME: {
			step(float(get_frame_delta()));
		} break;
	}
}

Error SceneTransition::change_scene_to_file(const String &in_path) {
	RETURN_VALUE_IF_MSG(phase != PHASE_IDLE, ERR_BUSY, "A scene change is already running.");
	RETURN_VALUE_IF_MSG(!is_inside_stage(), ERR_UNCONFIGURED, "The transition must be inside the stage.");
	// A scene that holds the transition is freed in the swap, and the reveal would never run.
	const Entity *current = get_stage()->get_current_scene();
	RETURN_VALUE_IF_MSG(current != nullptr && (current == this || current->is_ancestor_of(this)), ERR_UNCONFIGURED, "The transition must live outside the current scene, for example in an autoload.");

	const Error err = preload_scene(in_path);
	if (err != OK) {
		return err;
	}
	target = in_path;
	load_progress = 0.0f;
	_begin(PHASE_COVERING);
	set_frame_enabled(true);
	set_visible(true);
	return OK;
}

Error SceneTransition::reload_current_scene() {
	RETURN_VALUE_IF_MSG(!is_inside_stage(), ERR_UNCONFIGURED, "The transition must be inside the stage.");
	const Entity *current = get_stage()->get_current_scene();
	RETURN_VALUE_IF_NULL_MSG(current, ERR_UNCONFIGURED, "There is no current scene to reload.");
	const String path = current->get_scene_file_path();
	RETURN_VALUE_IF_MSG(path.is_empty(), ERR_UNCONFIGURED, "The current scene was not loaded from a file.");
	return change_scene_to_file(path);
}

Error SceneTransition::preload_scene(const String &in_path) {
	// A request for a missing file only fails later on the worker, after the screen is already hidden.
	RETURN_VALUE_IF_MSG(!ResourceLoader::exists(in_path, SCENE_TYPE), ERR_FILE_NOT_FOUND, vformat("There is no scene at '%s'.", in_path));
	// The loader counts requests and a collect ends only one, so a repeat request would leak the scene.
	if (ResourceLoader::load_threaded_get_status(in_path) != ResourceLoader::THREAD_LOAD_INVALID_RESOURCE) {
		return OK;
	}
	return ResourceLoader::load_threaded_request(in_path, SCENE_TYPE);
}

void SceneTransition::step(float in_delta_arg) {
	switch (phase) {
		case PHASE_IDLE:
			break;

		case PHASE_COVERING: {
			if (_advance(in_delta_arg, false)) {
				_begin(PHASE_LOADING);
				emit_signal(CACHED_NAME("covered"));
			}
		} break;

		case PHASE_LOADING: {
			_poll_load();
		} break;

		case PHASE_SWAPPING: {
			// The stage swaps at the end of its frame, so the new scene is current once nothing is pending.
			if (!get_stage()->is_scene_change_pending()) {
				_begin(PHASE_REVEALING);
			}
		} break;

		case PHASE_REVEALING: {
			if (_advance(in_delta_arg, true)) {
				_finish();
			}
		} break;
	}
}

void SceneTransition::_begin(Phase in_phase) {
	phase = in_phase;
	elapsed = 0.0f;
}

// Returns true once the run has used its whole duration.
bool SceneTransition::_advance(float in_delta_arg, bool in_revealing) {
	// A script can drive step by hand, and a negative delta would run the cover backwards.
	elapsed += MAX(in_delta_arg, 0.0f);
	const float progress = run_progress(elapsed, duration);
	const float eased = Tween::run_equation(transition, ease, progress, 0.0f, 1.0f, 1.0f);
	cover = in_revealing ? 1.0f - eased : eased;
	_show_cover();
	return progress >= 1.0f;
}

void SceneTransition::_show_cover() {
	if (pattern.is_valid()) {
		material->set_shader_parameter(CACHED_NAME("cover"), cover);
	} else {
		rect->set_color(Color(color, color.a * cover));
	}
}

void SceneTransition::_poll_load() {
	float progress = 0.0f;
	switch (ResourceLoader::load_threaded_get_status(target, &progress)) {
		case ResourceLoader::THREAD_LOAD_IN_PROGRESS: {
			if (progress != load_progress) {
				load_progress = progress;
				emit_signal(CACHED_NAME("load_progress"), progress);
			}
		} break;

		case ResourceLoader::THREAD_LOAD_LOADED: {
			load_progress = 1.0f;
			emit_signal(CACHED_NAME("load_progress"), 1.0f);
			_swap();
		} break;

		case ResourceLoader::THREAD_LOAD_FAILED: {
			// The loader keeps its record of a request until the result is collected.
			ResourceLoader::load_threaded_get(target);
			_fail();
		} break;

		default: {
			_fail();
		} break;
	}
}

void SceneTransition::_swap() {
	const Ref<Prefab> scene = ResourceLoader::load_threaded_get(target);
	if (scene.is_null() || get_stage()->change_scene_to_prefab(scene) != OK) {
		_fail();
		return;
	}
	_begin(PHASE_SWAPPING);
}

// The old scene is still current, so the screen is shown again and the game goes on.
void SceneTransition::_fail() {
	emit_signal(CACHED_NAME("failed"), target);
	_begin(PHASE_REVEALING);
}

void SceneTransition::_finish() {
	phase = PHASE_IDLE;
	cover = 0.0f;
	set_frame_enabled(false);
	set_visible(false);
	emit_signal(CACHED_NAME("revealed"));
}

void SceneTransition::set_duration(float in_seconds) {
	duration = MAX(in_seconds, 0.0f);
}

void SceneTransition::set_color(const Color &in_color) {
	color = in_color;
	_apply_look();
}

void SceneTransition::set_smoothness(float in_smoothness) {
	smoothness = CLAMP(in_smoothness, 0.0f, 1.0f);
	_apply_look();
}

void SceneTransition::set_inverted(bool in_inverted) {
	inverted = in_inverted;
	_apply_look();
}

void SceneTransition::set_pattern(const Ref<Texture2D> &in_pattern) {
	pattern = in_pattern;
	if (pattern.is_null()) {
		rect->set_material(Ref<Material>());
		_apply_look();
		return;
	}
	if (material.is_null()) {
		Ref<Shader> shader;
		shader.instantiate();
		shader->set_code(SceneTransitionShader::PATTERN);
		material.instantiate();
		material->set_shader(shader);
	}
	// The rect draws white and the shader supplies the colour and the alpha.
	rect->set_color(Color(1, 1, 1));
	rect->set_material(material);
	_apply_look();
}

// Writes the whole look. A frame writes only the cover.
void SceneTransition::_apply_look() {
	if (pattern.is_valid()) {
		material->set_shader_parameter(CACHED_NAME("pattern"), pattern);
		material->set_shader_parameter(CACHED_NAME("color"), color);
		material->set_shader_parameter(CACHED_NAME("smoothness"), smoothness);
		material->set_shader_parameter(CACHED_NAME("inverted"), inverted);
	}
	_show_cover();
}

void SceneTransition::register_members() {
	ClassRegistry::bind_method(D_METHOD("change_scene_to_file", "path"), &SceneTransition::change_scene_to_file);
	ClassRegistry::bind_method(D_METHOD("reload_current_scene"), &SceneTransition::reload_current_scene);
	ClassRegistry::bind_method(D_METHOD("preload_scene", "path"), &SceneTransition::preload_scene);
	ClassRegistry::bind_method(D_METHOD("step", "delta"), &SceneTransition::step);
	ClassRegistry::bind_method(D_METHOD("is_transitioning"), &SceneTransition::is_transitioning);
	ClassRegistry::bind_method(D_METHOD("is_loading"), &SceneTransition::is_loading);
	ClassRegistry::bind_method(D_METHOD("get_cover"), &SceneTransition::get_cover);
	ClassRegistry::bind_method(D_METHOD("get_load_progress"), &SceneTransition::get_load_progress);

	ClassRegistry::bind_method(D_METHOD("set_duration", "seconds"), &SceneTransition::set_duration);
	ClassRegistry::bind_method(D_METHOD("get_duration"), &SceneTransition::get_duration);
	ClassRegistry::bind_method(D_METHOD("set_color", "color"), &SceneTransition::set_color);
	ClassRegistry::bind_method(D_METHOD("get_color"), &SceneTransition::get_color);
	ClassRegistry::bind_method(D_METHOD("set_pattern", "pattern"), &SceneTransition::set_pattern);
	ClassRegistry::bind_method(D_METHOD("get_pattern"), &SceneTransition::get_pattern);
	ClassRegistry::bind_method(D_METHOD("set_smoothness", "smoothness"), &SceneTransition::set_smoothness);
	ClassRegistry::bind_method(D_METHOD("get_smoothness"), &SceneTransition::get_smoothness);
	ClassRegistry::bind_method(D_METHOD("set_inverted", "inverted"), &SceneTransition::set_inverted);
	ClassRegistry::bind_method(D_METHOD("is_inverted"), &SceneTransition::is_inverted);
	ClassRegistry::bind_method(D_METHOD("set_transition", "transition"), &SceneTransition::set_transition);
	ClassRegistry::bind_method(D_METHOD("get_transition"), &SceneTransition::get_transition);
	ClassRegistry::bind_method(D_METHOD("set_ease", "ease"), &SceneTransition::set_ease);
	ClassRegistry::bind_method(D_METHOD("get_ease"), &SceneTransition::get_ease);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "duration", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater,suffix:s"), "set_duration", "get_duration");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "color"), "set_color", "get_color");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "pattern", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D"), "set_pattern", "get_pattern");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "smoothness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_smoothness", "get_smoothness");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "inverted"), "set_inverted", "is_inverted");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "transition", PROPERTY_HINT_ENUM, "Linear,Sine,Quint,Quart,Quad,Expo,Elastic,Cubic,Circ,Bounce,Back,Spring"), "set_transition", "get_transition");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "ease", PROPERTY_HINT_ENUM, "In,Out,InOut,OutIn"), "set_ease", "get_ease");

	ADD_SIGNAL(MethodInfo("covered"));
	ADD_SIGNAL(MethodInfo("load_progress", PropertyInfo(Variant::FLOAT, "progress")));
	ADD_SIGNAL(MethodInfo("failed", PropertyInfo(Variant::STRING, "path")));
	ADD_SIGNAL(MethodInfo("revealed"));
}
