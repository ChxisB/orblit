/**************************************************************************/
/*  tile_set_atlas_source_editor_palette.cpp                              */

#include "tile_set_atlas_source_editor.h"

#include "core/object/callable_mp.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/settings/editor_settings.h"
#include "scene/stage/window.h"
#include "scene/ui/button.h"
#include "scene/ui/popup.h"
#include "scene/ui/tree.h"

namespace {

TileDataEditor *make_texture_origin_editor() {
	TileDataTextureOriginEditor *editor = heap_new(TileDataTextureOriginEditor);
	editor->setup_property_editor(Variant::VECTOR2I, "texture_origin");
	return editor;
}

TileDataEditor *make_modulate_editor() {
	TileDataDefaultEditor *editor = heap_new(TileDataDefaultEditor());
	editor->setup_property_editor(Variant::COLOR, "modulate", "", Color(1.0, 1.0, 1.0, 1.0));
	return editor;
}

TileDataEditor *make_z_index_editor() {
	TileDataDefaultEditor *editor = heap_new(TileDataDefaultEditor());
	editor->setup_property_editor(Variant::INT, "z_index");
	return editor;
}

TileDataEditor *make_y_sort_editor() {
	TileDataYSortEditor *editor = heap_new(TileDataYSortEditor);
	editor->setup_property_editor(Variant::INT, "y_sort_origin");
	return editor;
}

TileDataEditor *make_terrains_editor() {
	return heap_new(TileDataTerrainsEditor);
}

TileDataEditor *make_probability_editor() {
	TileDataDefaultEditor *editor = heap_new(TileDataDefaultEditor());
	editor->setup_property_editor(Variant::FLOAT, "probability", "", 1.0);
	return editor;
}

TileDataEditor *make_occlusion_layer_editor(int in_layer) {
	TileDataOcclusionShapeEditor *editor = heap_new(TileDataOcclusionShapeEditor());
	editor->set_occlusion_layer(in_layer);
	return editor;
}

TileDataEditor *make_physics_layer_editor(int in_layer) {
	TileDataCollisionEditor *editor = heap_new(TileDataCollisionEditor());
	editor->set_physics_layer(in_layer);
	return editor;
}

TileDataEditor *make_navigation_layer_editor(int in_layer) {
	TileDataNavigationEditor *editor = heap_new(TileDataNavigationEditor());
	editor->set_navigation_layer(in_layer);
	return editor;
}

// An editor for one property of every tile. A null label means the property name is shown instead.
struct SinglePropertySpec {
	const char *key;
	const char *label;
	TileDataEditor *(*make)();
};

const SinglePropertySpec FIRST_RENDERING_EDITORS[] = {
	{ "texture_origin", nullptr, make_texture_origin_editor },
	{ "modulate", nullptr, make_modulate_editor },
	{ "z_index", nullptr, make_z_index_editor },
	{ "y_sort_origin", nullptr, make_y_sort_editor },
};

// These follow the occlusion layers in the same group.
const SinglePropertySpec LAST_RENDERING_EDITORS[] = {
	{ "terrain_set", TTRC("Terrains"), make_terrains_editor },
	{ "probability", nullptr, make_probability_editor },
};

} // namespace

// One kind of tile data layer: the editor keys, how a row is named and what shows when the set has none.
struct TileSetAtlasSourceEditor::LayerEditorSpec {
	const char *key_format;
	const char *label_format;
	int (TileSet::*count_layers)() const;
	TileDataEditor *(*make)(int in_layer);
	const char *hint_text;
	const char *hint_tooltip;
};

TreeItem *TileSetAtlasSourceEditor::_add_tile_data_editor_group(TreeItem *in_root, const char *in_text, const Color &in_color) {
	TreeItem *group = palette.tree->create_item(in_root);
	group->set_custom_bg_color(0, in_color);
	group->set_selectable(0, false);
	group->set_disable_folding(true);
	group->set_text(0, in_text);
	return group;
}

TreeItem *TileSetAtlasSourceEditor::_add_tile_data_editor(TreeItem *in_parent, const String &in_property, const String &in_previously_selected, const String &in_text) {
	TreeItem *item = in_parent->create_child();
	item->set_auto_translate_mode(0, Entity::AUTO_TRANSLATE_MODE_DISABLED);
	item->set_text(0, in_text.is_empty() ? EditorPropertyNameProcessor::get_singleton()->process_name(in_property, EditorPropertyNameProcessor::STYLE_LOCALIZED) : in_text);
	item->set_metadata(0, in_property);
	if (in_property == in_previously_selected) {
		item->select(0);
	}
	return item;
}

void TileSetAtlasSourceEditor::_register_data_editor(const String &in_key, TileDataEditor *in_editor) {
	in_editor->hide();
	// Both canvases show the value of the edited property, so both must draw again when it changes.
	in_editor->connect("needs_redraw", member_callable((CanvasItem *)atlas_overlay.unscaled, &Control::queue_redraw));
	in_editor->connect("needs_redraw", member_callable((CanvasItem *)alternatives_overlay.unscaled, &Control::queue_redraw));
	data_editors[in_key] = in_editor;
}

void TileSetAtlasSourceEditor::_drop_data_editors_from(const char *in_key_format, int in_first) {
	for (int i = in_first; data_editors.has(vformat(in_key_format, i)); i++) {
		const String key = vformat(in_key_format, i);
		data_editors[key]->queue_destroy();
		data_editors.erase(key);
	}
}

void TileSetAtlasSourceEditor::_add_hint_item(TreeItem *in_group, const char *in_text, const char *in_tooltip, const Color &in_color) {
	TreeItem *item = palette.tree->create_item(in_group);
	item->set_icon(0, get_editor_theme_icon("Info"));
	item->set_icon_modulate(0, in_color);
	item->set_text(0, in_text);
	item->set_tooltip_text(0, in_tooltip);
	item->set_selectable(0, false);
	item->set_custom_color(0, in_color);
}

void TileSetAtlasSourceEditor::_update_layer_editors(TreeItem *in_group, const String &in_previously_selected, const Color &in_hint_color, const LayerEditorSpec &in_spec) {
	const int layer_count = (edited_set.ptr()->*in_spec.count_layers)();
	for (int layer = 0; layer < layer_count; layer++) {
		const String key = vformat(in_spec.key_format, layer);
		_add_tile_data_editor(in_group, key, in_previously_selected, vformat(TTR(in_spec.label_format), layer));
		if (!data_editors.has(key)) {
			_register_data_editor(key, in_spec.make(layer));
		}
	}
	_drop_data_editors_from(in_spec.key_format, layer_count);

	if (layer_count == 0 && in_spec.hint_text) {
		_add_hint_item(in_group, in_spec.hint_text, in_spec.hint_tooltip, in_hint_color);
	}
}

void TileSetAtlasSourceEditor::_update_custom_data_editors(TreeItem *in_group, const String &in_previously_selected, const Color &in_hint_color) {
	const int layer_count = edited_set->get_custom_data_layers_count();
	for (int layer = 0; layer < layer_count; layer++) {
		const String key = vformat("custom_data_%d", layer);
		const String layer_name = edited_set->get_custom_data_layer_name(layer);
		const Variant::Type layer_type = edited_set->get_custom_data_layer_type(layer);

		// A layer without a name always shows as "Custom Data 0".
		_add_tile_data_editor(in_group, key, in_previously_selected, layer_name.is_empty() ? vformat(TTR("Custom Data %d"), 0) : layer_name);

		// A new value type needs a new editor.
		TileDataEditor **existing = data_editors.getptr(key);
		if (existing && ((TileDataDefaultEditor *)*existing)->get_property_type() != layer_type) {
			(*existing)->queue_destroy();
			data_editors.erase(key);
		}
		if (!data_editors.has(key)) {
			TileDataDefaultEditor *editor = heap_new(TileDataDefaultEditor());
			editor->setup_property_editor(layer_type, key, layer_name);
			_register_data_editor(key, editor);
		}
	}
	_drop_data_editors_from("custom_data_%d", layer_count);

	if (layer_count == 0) {
		_add_hint_item(in_group, TTRC("No custom data layers"), TTRC("Create and customize custom data layers in the inspector of the TileSet resource."), in_hint_color);
	}
}

void TileSetAtlasSourceEditor::_attach_data_editors() {
	for (KeyValue<String, TileDataEditor *> &entry : data_editors) {
		TileDataEditor *editor = entry.value;
		if (!editor->get_parent()) {
			palette.editor_host->add_child(editor);
		}
		editor->set_tile_set(edited_set);

		// Each editor brings a toolbar that lives in the settings row, hidden until its editor is current.
		Control *toolbar = editor->get_toolbar();
		if (!toolbar->is_inside_stage()) {
			tools.data_toolbar_host->add_child(toolbar);
		}
		toolbar->hide();
	}
}

void TileSetAtlasSourceEditor::_update_tile_data_editors() {
	String previously_selected;
	if (palette.tree && palette.tree->get_selected()) {
		previously_selected = palette.tree->get_selected()->get_metadata(0);
	}

	palette.tree->clear();
	if (edited_set.is_null()) {
		return;
	}

	static const LayerEditorSpec OCCLUSION_LAYERS = { "occlusion_layer_%d", TTRC("Occlusion Layer %d"), &TileSet::get_occlusion_layers_count, make_occlusion_layer_editor, nullptr, nullptr };
	static const LayerEditorSpec PHYSICS_LAYERS = { "physics_layer_%d", TTRC("Physics Layer %d"), &TileSet::get_physics_layers_count, make_physics_layer_editor, TTRC("No physics layers"), TTRC("Create and customize physics layers in the inspector of the TileSet resource.") };
	static const LayerEditorSpec NAVIGATION_LAYERS = { "navigation_layer_%d", TTRC("Navigation Layer %d"), &TileSet::get_navigation_layers_count, make_navigation_layer_editor, TTRC("No navigation layers"), TTRC("Create and customize navigation layers in the inspector of the TileSet resource.") };

	TreeItem *root = palette.tree->create_item();
	palette.tree->add_theme_constant_override("v_separation", 1);
	palette.tree->add_theme_constant_override("h_separation", 3);
	const Color group_color = get_theme_color(CACHED_NAME("separator_color"), EditorStringName(Editor));
	const Color hint_color = get_theme_color("font_disabled_color", EditorStringName(Editor));

	const auto add_single_editors = [&](TreeItem *in_group, const auto &in_specs) {
		for (const SinglePropertySpec &spec : in_specs) {
			_add_tile_data_editor(in_group, spec.key, previously_selected, spec.label ? TTR(spec.label) : String());
			if (!data_editors.has(spec.key)) {
				_register_data_editor(spec.key, spec.make());
			}
		}
	};

	TreeItem *rendering = _add_tile_data_editor_group(root, TTRC("Rendering"), group_color);
	add_single_editors(rendering, FIRST_RENDERING_EDITORS);
	_update_layer_editors(rendering, previously_selected, hint_color, OCCLUSION_LAYERS);
	add_single_editors(rendering, LAST_RENDERING_EDITORS);

	_update_layer_editors(_add_tile_data_editor_group(root, TTRC("Physics"), group_color), previously_selected, hint_color, PHYSICS_LAYERS);
	_update_layer_editors(_add_tile_data_editor_group(root, TTRC("Navigation"), group_color), previously_selected, hint_color, NAVIGATION_LAYERS);
	_update_custom_data_editors(_add_tile_data_editor_group(root, TTRC("Custom Data"), group_color), previously_selected, hint_color);

	palette.tree->update_minimum_size();
	_attach_data_editors();

	const bool painting = _paint_active();
	palette.dropdown->set_visible(painting);
	TreeItem *chosen = palette.tree->get_selected();
	if (chosen) {
		palette.dropdown->set_text(chosen->get_text(0));
		palette.dropdown->set_auto_translate_mode(chosen->get_auto_translate_mode(0));
	} else {
		palette.dropdown->set_text(TTR("Select a property editor"));
	}
	palette.scroll->set_visible(painting);
}

void TileSetAtlasSourceEditor::_update_current_tile_data_editor() {
	String property;
	const BaseButton *tool = tools.group->get_pressed_button();
	TreeItem *chosen = palette.tree->get_selected();
	if (tool == tools.select && tile_inspector->is_visible() && !tile_inspector->get_selected_path().is_empty()) {
		const Vector<String> parts = tile_inspector->get_selected_path().split("/", true, 1);
		if (parts.size() >= 1) {
			// Terrain properties have no shared first component, so they map onto the set property.
			property = parts[0].begins_with("terrains_") ? String("terrain_set") : parts[0];
		}
	} else if (tool == tools.paint && chosen) {
		property = chosen->get_metadata(0);
		palette.dropdown->set_text(chosen->get_text(0));
		palette.dropdown->set_auto_translate_mode(chosen->get_auto_translate_mode(0));
	}

	for (const KeyValue<String, TileDataEditor *> &entry : data_editors) {
		entry.value->hide();
		entry.value->get_toolbar()->hide();
	}
	TileDataEditor **found = data_editors.getptr(property);
	active_data_editor = found ? *found : nullptr;

	if (active_data_editor) {
		current_property = property;
		const bool painting = _paint_active();
		active_data_editor->set_visible(painting);
		active_data_editor->get_toolbar()->set_visible(painting);
	}
}

void TileSetAtlasSourceEditor::_tile_data_editor_dropdown_button_draw() {
	if (!has_theme_icon(CACHED_NAME("arrow"), CACHED_NAME("OptionButton"))) {
		return;
	}

	Color tint = Color(1, 1, 1);
	if (get_theme_constant(CACHED_NAME("modulate_arrow"))) {
		switch (palette.dropdown->get_draw_mode()) {
			case BaseButton::DRAW_PRESSED:
				tint = get_theme_color(CACHED_NAME("font_pressed_color"));
				break;
			case BaseButton::DRAW_HOVER:
				tint = get_theme_color(CACHED_NAME("font_hover_color"));
				break;
			case BaseButton::DRAW_DISABLED:
				tint = get_theme_color(CACHED_NAME("font_disabled_color"));
				break;
			default:
				tint = palette.dropdown->has_focus() ? get_theme_color(CACHED_NAME("font_focus_color")) : get_theme_color(SCENE_NAME(font_color));
		}
	}

	const Ref<Texture2D> arrow = Control::get_theme_icon(CACHED_NAME("arrow"), CACHED_NAME("OptionButton"));
	const int arrow_margin = get_theme_constant(CACHED_NAME("arrow_margin"), CACHED_NAME("OptionButton"));
	const Size2 button_size = palette.dropdown->get_size();
	const int arrow_y = int(Math::abs((button_size.height - arrow->get_height()) / 2));
	const bool on_left = is_layout_rtl();
	arrow->draw(palette.dropdown->get_canvas_item(), Point2(on_left ? arrow_margin : button_size.width - arrow->get_width() - arrow_margin, arrow_y), tint);
}

void TileSetAtlasSourceEditor::_tile_data_editor_dropdown_button_pressed() {
	const Size2 button_size = palette.dropdown->get_size();
	palette.popup->set_position(palette.dropdown->get_screen_position() + Size2(0, button_size.height * get_global_transform().get_scale().y));
	palette.popup->set_size(Size2(button_size.width, 0));
	palette.popup->popup();
}

void TileSetAtlasSourceEditor::_tile_data_editors_tree_selected() {
	member_callable((Window *)palette.popup, &Window::hide).call_deferred();
	_update_current_tile_data_editor();
	atlas_overlay.queue_redraw();
	alternatives_overlay.queue_redraw();
}
