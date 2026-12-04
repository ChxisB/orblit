/**************************************************************************/
/*  game_menu_utils_jni.cpp                                               */

#include "game_menu_utils_jni.h"

#ifdef TOOLS_ENABLED
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/run/game_view_plugin.h"

_FORCE_INLINE_ static GameViewPlugin *_get_game_view_plugin() {
	RETURN_VALUE_IF_NULL(EditorNode::get_singleton(), nullptr);
	RETURN_VALUE_IF_NULL(EditorNode::get_singleton()->get_editor_main_screen(), nullptr);
	return Object::cast_to<GameViewPlugin>(EditorNode::get_editor_data().get_editor_by_name("Game"));
}

#endif

extern "C" {

JNIEXPORT void JNICALL Java_org_orblitengine_orblit_editor_utils_GameMenuUtils_setSuspend(JNIEnv *env, jclass clazz, jboolean enabled) {
#ifdef TOOLS_ENABLED
	GameViewPlugin *game_view_plugin = _get_game_view_plugin();
	if (game_view_plugin != nullptr && game_view_plugin->get_debugger().is_valid()) {
		game_view_plugin->get_debugger()->set_suspend(enabled);
	}
#endif
}

JNIEXPORT void JNICALL Java_org_orblitengine_orblit_editor_utils_GameMenuUtils_nextFrame(JNIEnv *env, jclass clazz) {
#ifdef TOOLS_ENABLED
	GameViewPlugin *game_view_plugin = _get_game_view_plugin();
	if (game_view_plugin != nullptr && game_view_plugin->get_debugger().is_valid()) {
		game_view_plugin->get_debugger()->next_frame();
	}
#endif
}

JNIEXPORT void JNICALL Java_org_orblitengine_orblit_editor_utils_GameMenuUtils_setNodeType(JNIEnv *env, jclass clazz, jint type) {
#ifdef TOOLS_ENABLED
	GameViewPlugin *game_view_plugin = _get_game_view_plugin();
	if (game_view_plugin != nullptr && game_view_plugin->get_debugger().is_valid()) {
		game_view_plugin->get_debugger()->set_node_type(type);
	}
#endif
}

JNIEXPORT void JNICALL Java_org_orblitengine_orblit_editor_utils_GameMenuUtils_setSelectMode(JNIEnv *env, jclass clazz, jint mode) {
#ifdef TOOLS_ENABLED
	GameViewPlugin *game_view_plugin = _get_game_view_plugin();
	if (game_view_plugin != nullptr && game_view_plugin->get_debugger().is_valid()) {
		game_view_plugin->get_debugger()->set_select_mode(mode);
	}
#endif
}

JNIEXPORT void JNICALL Java_org_orblitengine_orblit_editor_utils_GameMenuUtils_setSelectionVisible(JNIEnv *env, jclass clazz, jboolean visible) {
#ifdef TOOLS_ENABLED
	GameViewPlugin *game_view_plugin = _get_game_view_plugin();
	if (game_view_plugin != nullptr && game_view_plugin->get_debugger().is_valid()) {
		game_view_plugin->get_debugger()->set_selection_visible(visible);
	}
#endif
}

JNIEXPORT void JNICALL Java_org_orblitengine_orblit_editor_utils_GameMenuUtils_setSelectionAvoidLocked(JNIEnv *env, jclass clazz, jboolean enabled) {
#ifdef TOOLS_ENABLED
	GameViewPlugin *game_view_plugin = _get_game_view_plugin();
	if (game_view_plugin != nullptr && game_view_plugin->get_debugger().is_valid()) {
		game_view_plugin->get_debugger()->set_selection_avoid_locked(enabled);
	}
#endif
}

JNIEXPORT void JNICALL Java_org_orblitengine_orblit_editor_utils_GameMenuUtils_setSelectionPreferGroup(JNIEnv *env, jclass clazz, jboolean enabled) {
#ifdef TOOLS_ENABLED
	GameViewPlugin *game_view_plugin = _get_game_view_plugin();
	if (game_view_plugin != nullptr && game_view_plugin->get_debugger().is_valid()) {
		game_view_plugin->get_debugger()->set_selection_prefer_group(enabled);
	}
#endif
}

JNIEXPORT void JNICALL Java_org_orblitengine_orblit_editor_utils_GameMenuUtils_setCameraOverride(JNIEnv *env, jclass clazz, jboolean enabled) {
#ifdef TOOLS_ENABLED
	GameViewPlugin *game_view_plugin = _get_game_view_plugin();
	if (game_view_plugin != nullptr && game_view_plugin->get_debugger().is_valid()) {
		game_view_plugin->get_debugger()->set_camera_override(enabled);
	}
#endif
}

JNIEXPORT void JNICALL Java_org_orblitengine_orblit_editor_utils_GameMenuUtils_setCameraManipulateMode(JNIEnv *env, jclass clazz, jint mode) {
#ifdef TOOLS_ENABLED
	GameViewPlugin *game_view_plugin = _get_game_view_plugin();
	if (game_view_plugin != nullptr && game_view_plugin->get_debugger().is_valid()) {
		game_view_plugin->get_debugger()->set_camera_manipulate_mode(static_cast<EditorDebuggerNode::CameraOverride>(mode));
	}
#endif
}

JNIEXPORT void JNICALL Java_org_orblitengine_orblit_editor_utils_GameMenuUtils_resetCamera2DPosition(JNIEnv *env, jclass clazz) {
#ifdef TOOLS_ENABLED
	GameViewPlugin *game_view_plugin = _get_game_view_plugin();
	if (game_view_plugin != nullptr && game_view_plugin->get_debugger().is_valid()) {
		game_view_plugin->get_debugger()->reset_camera_2d_position();
	}
#endif
}

JNIEXPORT void JNICALL Java_org_orblitengine_orblit_editor_utils_GameMenuUtils_resetCamera3DPosition(JNIEnv *env, jclass clazz) {
#ifdef TOOLS_ENABLED
	GameViewPlugin *game_view_plugin = _get_game_view_plugin();
	if (game_view_plugin != nullptr && game_view_plugin->get_debugger().is_valid()) {
		game_view_plugin->get_debugger()->reset_camera_3d_position();
	}
#endif
}

JNIEXPORT void JNICALL Java_org_orblitengine_orblit_editor_utils_GameMenuUtils_playMainScene(JNIEnv *env, jclass clazz) {
#ifdef TOOLS_ENABLED
	if (EditorInterface::get_singleton()) {
		EditorInterface::get_singleton()->play_main_scene();
	}
#endif
}

JNIEXPORT void JNICALL Java_org_orblitengine_orblit_editor_utils_GameMenuUtils_setDebugMuteAudio(JNIEnv *env, jclass clazz, jboolean enabled) {
#ifdef TOOLS_ENABLED
	GameViewPlugin *game_view_plugin = _get_game_view_plugin();
	if (game_view_plugin != nullptr && game_view_plugin->get_debugger().is_valid()) {
		game_view_plugin->get_debugger()->set_debug_mute_audio(enabled);
	}
#endif
}

JNIEXPORT void JNICALL Java_org_orblitengine_orblit_editor_utils_GameMenuUtils_resetTimeScale(JNIEnv *env, jclass clazz) {
#ifdef TOOLS_ENABLED
	GameViewPlugin *game_view_plugin = _get_game_view_plugin();
	if (game_view_plugin != nullptr && game_view_plugin->get_debugger().is_valid()) {
		game_view_plugin->get_debugger()->reset_time_scale();
	}
#endif
}

JNIEXPORT void JNICALL Java_org_orblitengine_orblit_editor_utils_GameMenuUtils_setTimeScale(JNIEnv *env, jclass clazz, jdouble scale) {
#ifdef TOOLS_ENABLED
	GameViewPlugin *game_view_plugin = _get_game_view_plugin();
	if (game_view_plugin != nullptr && game_view_plugin->get_debugger().is_valid()) {
		game_view_plugin->get_debugger()->set_time_scale(scale);
	}
#endif
}
}
