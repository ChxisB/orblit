/**************************************************************************/
/*  tile_set_atlas_source_editor_refresh.cpp                              */

#include "tile_set_atlas_source_editor.h"
#include "tiles_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/button.h"

void TileSetAtlasSourceEditor::_update_tile_id_label() {
	if (selected_tiles.size() != 1) {
		tools.tile_id->hide();
		return;
	}
	const TileSelection &only = selected_tiles.front()->get();
	tools.tile_id->set_text(vformat("%d, %s, %d", edited_source_id, only.tile, only.alternative));
	tools.tile_id->set_tooltip_text(vformat(TTR("Selected tile:\nSource: %d\nAtlas coordinates: %s\nAlternative: %d"), edited_source_id, only.tile, only.alternative));
	tools.tile_id->show();
}

void TileSetAtlasSourceEditor::_update_source_inspector() {
	Object *inspected = source_inspector->get_edited_object();
	if (inspected) {
		const Ref<TileSetAtlasSourceProxyObject> current(inspected);
		if (current.is_valid() && current->get_edited() == edited_source) {
			return;
		}
	}
	source_proxy.instantiate();
	source_proxy->connect(CoreStringName(changed), member_callable(this, &TileSetAtlasSourceEditor::_atlas_source_proxy_object_changed).bind(source_proxy));
	source_proxy->edit(edited_set, edited_source, edited_source_id);
	source_inspector->edit(source_proxy.ptr());
}

void TileSetAtlasSourceEditor::_update_fix_selected_and_hovered_tiles() {
	// Tiles can vanish through undo or through edits outside the editor, so what is kept must still exist.
	for (RBSet<TileSelection>::Element *current = selected_tiles.front(); current;) {
		RBSet<TileSelection>::Element *following = current->next();
		const TileSelection &tile = current->get();
		if (!edited_source->has_tile(tile.tile) || !edited_source->has_alternative_tile(tile.tile, tile.alternative)) {
			selected_tiles.erase(current);
		}
		current = following;
	}

	if (!edited_source->has_tile(hovered_cell)) {
		hovered_cell = TileSetSource::INVALID_ATLAS_COORDS;
	}
	const Vector2i hovered_tile(hovered_alternative.x, hovered_alternative.y);
	if (!edited_source->has_tile(hovered_tile) || !edited_source->has_alternative_tile(hovered_tile, hovered_alternative.z)) {
		hovered_alternative = _no_hovered_alternative();
	}
}

void TileSetAtlasSourceEditor::_update_atlas_source_inspector() {
	source_inspector->set_visible(_setup_active());
	source_inspector->set_read_only(read_only);
}

void TileSetAtlasSourceEditor::_update_tile_inspector() {
	tile_inspector->edit(nullptr);
	if (!_select_active()) {
		tile_inspector->hide();
		no_tile_label->hide();
	} else {
		const bool has_selection = !selected_tiles.is_empty();
		if (has_selection) {
			if (tile_proxy.is_null() || tile_proxy->is_different(edited_source, selected_tiles)) {
				tile_proxy.instantiate(this);
				tile_proxy->connect(CoreStringName(changed), member_callable(this, &TileSetAtlasSourceEditor::_tile_proxy_object_changed));
			}
			tile_proxy->edit(edited_source, selected_tiles);
			tile_inspector->edit(tile_proxy.ptr());
		}
		tile_inspector->set_visible(has_selection);
		no_tile_label->set_visible(!has_selection);
	}
	tile_inspector->set_read_only(read_only);
}

void TileSetAtlasSourceEditor::_update_help_text() {
	const bool setup = _setup_active();
	help_label->set_visible(setup || _select_active());
	if (setup) {
		help_label->set_text(vformat(TTR("Hold %s to create multiple tiles.") + "\n" + TTR("Hold %s to create big tiles."), keycode_get_string(Key::CMD_OR_CTRL), keycode_get_string(Key::SHIFT)));
	} else if (_select_active()) {
		help_label->set_text(vformat(TTR("Hold %s to select multiple regions."), keycode_get_string(Key::SHIFT)));
	}
}

void TileSetAtlasSourceEditor::_update_alternative_buttons() {
	// While painting, the alternatives column is only a canvas, so it gets no buttons.
	if (_paint_active()) {
		return;
	}

	const StringName flat_states[] = { CoreStringName(normal), SCENE_NAME(hover), "focus", SCENE_NAME(pressed) };
	const Vector2 base_size = edited_source->get_texture_region_size();
	const int base_side = MIN(base_size.x, base_size.y);

	Vector2i next_button_pos;
	for (int i = 0; i < edited_source->get_tiles_count(); i++) {
		const Vector2i tile_id = edited_source->get_tile_id(i);
		const int alternative_count = edited_source->get_alternative_tiles_count(tile_id);
		if (alternative_count <= 1) {
			continue;
		}

		// The button sits right of the widest alternative and is centered on the tallest one.
		int row_height = 0;
		next_button_pos.x = 0;
		for (int j = 1; j < alternative_count; j++) {
			const Rect2i alternative_rect = atlas_view->get_alternative_tile_rect(tile_id, edited_source->get_alternative_tile_id(tile_id, j));
			next_button_pos.x = MAX(next_button_pos.x, alternative_rect.get_end().x);
			row_height = MAX(row_height, alternative_rect.size.y);
		}

		Button *button = heap_new(Button);
		button->set_flat(true);
		button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
		for (const StringName &state : flat_states) {
			button->add_theme_style_override(state, heap_new(StyleBoxEmpty));
		}
		button->add_theme_constant_override("align_to_largest_stylebox", false);
		button->set_mouse_filter(Control::MOUSE_FILTER_PASS);
		button->connect(SCENE_NAME(pressed), member_callable(this, &TileSetAtlasSourceEditor::_tile_alternatives_create_button_pressed).bind(tile_id));
		button->set_rect(Rect2(Vector2(next_button_pos.x, next_button_pos.y + (row_height - base_size.y) / 2.0), Vector2(base_side, base_side)));
		button->set_expand_icon(true);
		alternatives_overlay.scaled->add_child(button);

		next_button_pos.y += row_height;
	}
	atlas_view->set_padding(Side::SIDE_RIGHT, base_side);
}

void TileSetAtlasSourceEditor::_update_atlas_view() {
	atlas_view->set_atlas_source(*edited_set, edited_source, edited_source_id);

	for (int i = 0; i < alternatives_overlay.scaled->get_child_count(); i++) {
		alternatives_overlay.scaled->get_child(i)->queue_destroy();
	}
	if (edited_set.is_null()) {
		return;
	}

	_update_help_text();
	_update_alternative_buttons();
	_queue_redraw_all();
	TilesEditorUtils::get_singleton()->synchronize_atlas_view(atlas_view);
}

void TileSetAtlasSourceEditor::_update_toolbar() {
	const BaseButton *active_tool = tools.group->get_pressed_button();
	const bool is_known_tool = active_tool == tools.setup || active_tool == tools.select || active_tool == tools.paint;
	if (!is_known_tool) {
		return;
	}
	// Only the paint tool shows the toolbar of the current tile data editor, and only setup has the other two.
	if (active_data_editor) {
		active_data_editor->get_toolbar()->set_visible(active_tool == tools.paint);
	}
	tools.erase->set_visible(active_tool == tools.setup);
	tools.advanced->set_visible(active_tool == tools.setup);
}

void TileSetAtlasSourceEditor::_update_buttons() {
	tools.paint->set_disabled(read_only);
	tools.paint->set_tooltip_text(read_only ? TTRC("TileSet is in read-only mode. Make the resource unique to edit TileSet properties.") : TTRC("Paint properties."));
	tools.erase->set_disabled(read_only);
	tools.advanced->set_disabled(read_only);
}

void TileSetAtlasSourceEditor::_tile_atlas_view_transform_changed() {
	atlas_overlay.queue_redraw();
}

void TileSetAtlasSourceEditor::_tile_atlas_control_mouse_exited() {
	hovered_cell = TileSetSource::INVALID_ATLAS_COORDS;
	atlas_overlay.queue_redraw();
	atlas_view->queue_redraw();
}
