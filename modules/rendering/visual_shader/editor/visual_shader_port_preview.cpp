/**************************************************************************/
/*  visual_shader_port_preview.cpp                                        */

#include "visual_shader_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/material.h"
#include "scene/ui/texture_rect.h"

namespace {
Ref<Shader> build_port_shader(ShaderGraph *in_graph, int in_node_id, int in_port) {
	Vector<ShaderGraph::DefaultTextureParam> default_textures;
	const String code = in_graph->generate_preview_shader(in_node_id, in_port, default_textures);

	Ref<Shader> built;
	built.instantiate();
	built->set_code(code);
	for (const ShaderGraph::DefaultTextureParam &texture : default_textures) {
		int slot = 0;
		for (const Ref<Texture> &image : texture.params) {
			built->set_default_texture_parameter(texture.name, image, slot++);
		}
	}
	return built;
}

// The new material starts with the values the old one had, so a preview does not flicker back to defaults.
void copy_uniform_values(const Ref<ShaderMaterial> &in_from, const Ref<ShaderMaterial> &in_to) {
	if (in_from.is_null() || in_from->get_shader().is_null()) {
		return;
	}
	List<PropertyInfo> uniforms;
	in_from->get_shader()->get_shader_uniform_list(&uniforms);
	for (const PropertyInfo &uniform : uniforms) {
		in_to->set_shader_parameter(uniform.name, in_from->get_shader_parameter(uniform.name));
	}
}
} //namespace

void VisualShaderNodePortPreview::_shader_changed() {
	if (!is_valid || shader_graph.is_null()) {
		return;
	}
	Ref<ShaderMaterial> fresh;
	fresh.instantiate();
	fresh->set_shader(build_port_shader(shader_graph.ptr(), node, port));
	copy_uniform_values(preview_mat, fresh);
	set_material(fresh);
}

void VisualShaderNodePortPreview::setup(const Ref<ShaderGraph> &in_shader_graph, Ref<ShaderMaterial> &in_preview_material, bool in_has_transparency, int in_node_arg, int in_port_arg, bool in_is_valid) {
	if (in_has_transparency) {
		checkerboard = heap_new(TextureRect);
		checkerboard->set_stretch_mode(TextureRect::STRETCH_TILE);
		checkerboard->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
		checkerboard->set_draw_behind_parent(true);
		add_child(checkerboard);
	}

	set_mouse_filter(MOUSE_FILTER_PASS);
	shader_graph = in_shader_graph;
	shader_graph->connect("graph_changed", member_callable(this, &VisualShaderNodePortPreview::_shader_changed), CONNECT_DEFERRED);
	preview_mat = in_preview_material;
	port = in_port_arg;
	node = in_node_arg;
	is_valid = in_is_valid;
	queue_redraw();
	_shader_changed();
}

Size2 VisualShaderNodePortPreview::get_minimum_size() const {
	const int side = GET_EDITOR_SETTING("editors/visual_editors/visual_shader/port_preview_size");
	return Size2(side, side) * EDSCALE;
}

void VisualShaderNodePortPreview::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED && checkerboard != nullptr) {
		checkerboard->set_texture(get_theme_icon(CACHED_NAME("GuiMiniCheckerboard"), EditorStringName(EditorIcons)));
	}
	if (in_what != NOTIFICATION_DRAW) {
		return;
	}

	// One quad that covers the control. A port that cannot be previewed shows black.
	const Size2 extent = get_size();
	const Vector<Vector2> corners = { Vector2(), Vector2(extent.width, 0), extent, Vector2(0, extent.height) };
	const Vector<Vector2> uvs = { Vector2(0, 0), Vector2(1, 0), Vector2(1, 1), Vector2(0, 1) };
	Vector<Color> tints;
	tints.resize(4);
	tints.fill(is_valid ? Color(1, 1, 1, 1) : Color(0, 0, 0, 1));
	draw_primitive(corners, tints, uvs);
}
