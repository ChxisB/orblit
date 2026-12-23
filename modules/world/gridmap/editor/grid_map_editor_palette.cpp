/**************************************************************************/
/*  grid_map_editor_palette.cpp                                           */

#include "grid_map_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/scene/spatial/mesh_library_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_zoom_widget.h"
#include "editor/widgets/filter_line_edit.h"
#include "scene/ui/button.h"
#include "scene/ui/item_list.h"
#include "scene/ui/label.h"
#include "scene/ui/tree.h"

namespace {

struct PaletteEntry {
	String name;
	int id = 0;
	bool operator<(const PaletteEntry &in_other) const { return name < in_other.name; }
};

} //namespace

void GridMapEditor::update_layout(EditorDock::DockLayout in_layout, int in_slot) {
	if (categories->is_visible()) {
		item_palette_mc->set_theme_type_variation("");
		mesh_library_palette->set_theme_type_variation("ItemListSecondary");
		mesh_library_palette->set_scroll_hint_mode(ItemList::SCROLL_HINT_MODE_DISABLED);
		return;
	}

	// Without the category tree the palette has the whole dock, and it scrolls toward the edge it sits at.
	const bool at_bottom = in_slot == EditorDock::DOCK_SLOT_BOTTOM;
	mesh_library_palette->set_theme_type_variation("");
	item_palette_mc->set_theme_type_variation(at_bottom ? "NoBorderHorizontal" : "NoBorderHorizontalBottom");
	mesh_library_palette->set_scroll_hint_mode(at_bottom ? ItemList::SCROLL_HINT_MODE_BOTH : ItemList::SCROLL_HINT_MODE_TOP);
}

void GridMapEditor::_set_display_mode(int in_mode) {
	if (display_mode == in_mode) {
		return;
	}

	const bool as_list = in_mode == DISPLAY_LIST;
	mode_list->set_pressed(as_list);
	mode_thumbnail->set_pressed(!as_list);

	display_mode = in_mode;
	update_palette();
}

void GridMapEditor::_text_changed(const String &in_text) {
	update_palette();
}

void GridMapEditor::_icon_size_changed(float in_value) {
	mesh_library_palette->set_icon_scale(in_value);
	update_palette();
}

void GridMapEditor::_mesh_library_palette_input(const Ref<InputEvent> &in_ie) {
	const Ref<InputEventMouseButton> wheel = in_ie;
	if (wheel.is_null() || !wheel->is_pressed() || !wheel->is_command_or_control_pressed()) {
		return;
	}

	// Ctrl and the wheel zoom the previews.
	const MouseButton which = wheel->get_button_index();
	if (which != MouseButton::WHEEL_UP && which != MouseButton::WHEEL_DOWN) {
		return;
	}
	const double zoom_step = which == MouseButton::WHEEL_UP ? 0.2 : -0.2;
	zoom_widget->set_zoom(zoom_widget->get_zoom() + zoom_step);
	zoom_widget->emit_signal(CACHED_NAME("zoom_changed"), zoom_widget->get_zoom());
	accept_event();
}

void GridMapEditor::_item_selected_cbk(int in_index) {
	selected_palette = mesh_library_palette->get_item_metadata(in_index);
	_update_cursor_instance();
}

void GridMapEditor::_update_resource_preview(const String &in_path, const Ref<Texture2D> &in_preview, const Ref<Texture2D> &in_small_preview, int in_idx_arg) {
	if (in_idx_arg < mesh_library_palette->get_item_count()) {
		mesh_library_palette->set_item_icon(in_idx_arg, in_preview);
	}
}

void GridMapEditor::_set_palette_columns(float in_min_size) {
	mesh_library_palette->clear();
	// Thumbnails sit above their names in columns that grow with the zoom, and a list has one column.
	const bool as_thumbnails = display_mode == DISPLAY_THUMBNAIL;
	if (as_thumbnails || display_mode == DISPLAY_LIST) {
		mesh_library_palette->set_max_columns(0);
		mesh_library_palette->set_icon_mode(as_thumbnails ? ItemList::ICON_MODE_TOP : ItemList::ICON_MODE_LEFT);
		mesh_library_palette->set_fixed_column_width(as_thumbnails ? in_min_size * MAX(zoom_widget->get_zoom(), 1.5) : 0);
	}
	mesh_library_palette->set_max_text_lines(2);
	mesh_library_palette->set_fixed_icon_size(Size2(in_min_size, in_min_size));
}

// Without a library there is nothing to filter, and the hint takes the place of the list.
void GridMapEditor::_set_palette_usable(bool in_usable) {
	search_box->set_editable(in_usable);
	info_message->set_visible(!in_usable);
}

void GridMapEditor::_add_palette_item(int in_item_id, const String &in_name) {
	const int list_id = mesh_library_palette->add_item("");

	// An item without a name is listed by its id, and the id is also its tooltip.
	String shown = in_name;
	if (shown.is_empty()) {
		shown = "#" + itos(in_item_id);
		mesh_library_palette->set_item_tooltip(list_id, shown);
	}
	mesh_library_palette->set_item_text(list_id, shown);
	mesh_library_palette->set_item_metadata(list_id, in_item_id);

	const Ref<Texture2D> preview = mesh_library->get_item_preview(in_item_id);
	if (preview.is_valid()) {
		mesh_library_palette->set_item_icon(list_id, preview);
		return;
	}
	// The preview of the item's mesh stands in until the item has one.
	const Ref<Mesh> mesh = mesh_library->get_item_mesh(in_item_id);
	if (mesh.is_valid()) {
		EditorResourcePreview::get_singleton()->queue_edited_resource_preview(mesh, member_callable(this, &GridMapEditor::_update_resource_preview).bind(list_id));
	}
}

void GridMapEditor::update_palette() {
	const float preview_size = GET_EDITOR_SETTING("editors/grid_map/preview_size");
	_set_palette_columns(preview_size * EDSCALE);

	if (mesh_library.is_null()) {
		search_box->set_text("");
		_set_palette_usable(false);
		return;
	}
	_set_palette_usable(true);

	// The selected category lists its own items, and no category lists them all.
	TreeItem *category = categories->get_selected();
	Vector<int> item_ids;
	if (category) {
		item_ids = category->get_metadata(0);
	} else {
		item_ids = mesh_library->get_item_list();
	}

	List<PaletteEntry> ordered;
	for (int item_id : item_ids) {
		PaletteEntry entry;
		entry.id = item_id;
		entry.name = mesh_library->get_item_name(item_id);
		ordered.push_back(entry);
	}
	ordered.sort();

	const String searched = search_box->get_text().strip_edges().to_lower();
	for (const PaletteEntry &entry : ordered) {
		const String category_path = String(mesh_library->get_item_category(entry.id));
		if (GridMapEditorRules::matches_search(entry.name, category_path, searched)) {
			_add_palette_item(entry.id, entry.name);
		}
	}
}

void GridMapEditor::_on_categories_item_activated() {
	TreeItem *activated = categories->get_selected();
	if (activated) {
		activated->set_collapsed(!activated->is_collapsed());
	}
}

void GridMapEditor::_add_child_categories_recursive(Tree *in_item_tree, TreeItem *in_ti_parent, const StringName &in_category, const GridMapEditorRules::CategoryMap &in_mapping) {
	Vector<int> member_ids;
	const AHashMap<StringName, HashSet<int>>::ConstIterator members = in_mapping.items.find(in_category);
	if (members) {
		for (int item_id : members->value) {
			member_ids.push_back(item_id);
		}
	}

	// A path such as "walls/stone" shows as its last part.
	const Vector<String> parts = String(in_category).split("/", false);
	TreeItem *entry = in_item_tree->create_item(in_ti_parent);
	entry->set_collapsed(true);
	entry->set_text(0, parts[parts.size() - 1]);
	entry->set_metadata(0, member_ids);
	entry->set_text(1, vformat("(%d)", member_ids.size()));

	const AHashMap<StringName, HashSet<StringName>>::ConstIterator children = in_mapping.children.find(in_category);
	if (children) {
		for (const StringName &child : children->value) {
			_add_child_categories_recursive(in_item_tree, entry, child, in_mapping);
		}
	}
}

void GridMapEditor::_rebuild_categories() {
	RETURN_IF_NULL(categories);

	const bool has_library = mesh_library.is_valid();
	categories->clear();
	if (!has_library) {
		categories->hide();
		update_layout(get_current_layout(), get_current_slot());
		return;
	}

	const Vector<int> item_ids = mesh_library->get_item_list();
	categories->create_item();
	TreeItem *all_items = categories->get_root();
	all_items->set_text(0, TTRC("All"));
	all_items->set_text(1, vformat("(%d)", item_ids.size()));
	all_items->set_metadata(0, item_ids);

	LocalVector<GridMapEditorRules::CategoryItem> listed;
	for (const int item_id : item_ids) {
		GridMapEditorRules::CategoryItem item;
		item.id = item_id;
		item.category = String(mesh_library->get_item_category(item_id));
		listed.push_back(item);
	}
	const GridMapEditorRules::CategoryMap mapping = GridMapEditorRules::build_category_map(listed);
	for (const StringName &root : mapping.roots) {
		_add_child_categories_recursive(categories, all_items, root, mapping);
	}

	// The tree shows only when the items have categories.
	categories->set_visible(!mapping.roots.is_empty());
	update_layout(get_current_layout(), get_current_slot());
	update_palette();
}

void GridMapEditor::_watch_mesh_library(bool in_watch) {
	if (mesh_library.is_null()) {
		return;
	}
	if (in_watch) {
		mesh_library->connect_changed(member_callable(this, &GridMapEditor::update_palette));
		mesh_library->connect(CoreStringName(changed), member_callable(this, &GridMapEditor::_rebuild_categories));
	} else {
		mesh_library->disconnect_changed(member_callable(this, &GridMapEditor::update_palette));
		mesh_library->disconnect_changed(member_callable(this, &GridMapEditor::_rebuild_categories));
	}
}

void GridMapEditor::_update_mesh_library() {
	RETURN_IF_NULL(node);

	const Ref<MeshLibrary> current = node->get_mesh_library();
	if (current == mesh_library) {
		return;
	}
	_watch_mesh_library(false);
	mesh_library = current;

	// The library editor follows the library of the map.
	MeshLibraryEditorPlugin *library_editor = MeshLibraryEditorPlugin::get_singleton();
	if (mesh_library.is_valid()) {
		_watch_mesh_library(true);
		if (library_editor) {
			library_editor->edit(*mesh_library);
			library_editor->open_editor();
		}
	} else if (library_editor) {
		library_editor->edit(nullptr);
		library_editor->make_visible(false);
	}

	update_palette();
	// The first tile is the default, when there is one.
	ItemList *tiles = mesh_library_palette;
	const bool none_current = tiles->get_current() == -1;
	if (none_current && tiles->get_item_count() > 0) {
		tiles->set_current(0);
		selected_palette = tiles->get_item_metadata(0);
	}
	// The cursor and the grid depend on the library, which may have changed or gone.
	_update_cursor_instance();
	update_grid();
}
