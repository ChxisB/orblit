/**************************************************************************/
/*  tiles_editor_plugin.cpp                                               */

#include "tiles_editor_plugin.h"

#include "../tile_map_layer.h"
#include "../tile_set.h"
#include "tile_set_editor.h"

#include "core/object/callable_mp.h"
#include "core/os/mutex.h"
#include "core/os/os.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/image_texture.h"
#include "scene/stage/stage.h"
#include "scene/ui/control.h"
#include "systems/rendering/rendering_system.h"

TilesEditorUtils *TilesEditorUtils::singleton = nullptr;
TileMapEditorPlugin *tile_map_plugin_singleton = nullptr;
TileSetEditorPlugin *tile_set_plugin_singleton = nullptr;

void TilesEditorUtils::_preview_frame_started() {
	RS::get_singleton()->request_frame_drawn_callback(member_callable(this, &TilesEditorUtils::_pattern_preview_done));
}

void TilesEditorUtils::_pattern_preview_done() {
	pattern_preview_done.post();
}

void TilesEditorUtils::_thread_func(void *ud) {
	TilesEditorUtils *te = static_cast<TilesEditorUtils *>(ud);
	set_current_thread_safe_for_nodes(true);
	te->_thread();
}

void TilesEditorUtils::_thread() {
	pattern_thread_exited.clear();
	while (!pattern_thread_exit.is_set()) {
		pattern_preview_sem.wait();

		pattern_preview_mutex.lock();
		if (pattern_preview_queue.is_empty()) {
			pattern_preview_mutex.unlock();
		} else {
			QueueItem item = pattern_preview_queue.front()->get();
			pattern_preview_queue.pop_front();
			pattern_preview_mutex.unlock();

			int thumbnail_size = GET_EDITOR_SETTING("filesystem/file_dialog/thumbnail_size");
			thumbnail_size *= EDSCALE;
			Vector2 thumbnail_size2 = Vector2(thumbnail_size, thumbnail_size);

			if (item.pattern.is_valid() && !item.pattern->is_empty()) {
				// Generate the pattern preview
				SubViewport *viewport = heap_new(SubViewport);
				viewport->set_size(thumbnail_size2);
				viewport->set_disable_input(true);
				viewport->set_transparent_background(true);
				viewport->set_update_mode(SubViewport::UPDATE_ONCE);

				TileMapLayer *tile_map_layer = heap_new(TileMapLayer);
				tile_map_layer->set_tile_set(item.tile_set);
				tile_map_layer->set_pattern(Vector2(), item.pattern);
				viewport->add_child(tile_map_layer);

				Rect2 encompassing_rect;
				encompassing_rect.set_position(tile_map_layer->map_to_local(tile_map_layer->get_tile_map_layer_data().begin()->key));
				for (KeyValue<Vector2i, CellData> kv : tile_map_layer->get_tile_map_layer_data()) {
					Vector2i cell = kv.key;
					Vector2 world_pos = tile_map_layer->map_to_local(cell);
					encompassing_rect.expand_to(world_pos);

					// Texture.
					Ref<TileSetAtlasSource> atlas_source = item.tile_set->get_source(tile_map_layer->get_cell_source_id(cell));
					if (atlas_source.is_valid()) {
						Vector2i coords = tile_map_layer->get_cell_atlas_coords(cell);
						int alternative = tile_map_layer->get_cell_alternative_tile(cell);

						if (atlas_source->has_tile(coords) && atlas_source->has_alternative_tile(coords, alternative)) {
							Vector2 center = world_pos - atlas_source->get_tile_data(coords, alternative)->get_texture_origin();
							encompassing_rect.expand_to(center - atlas_source->get_tile_texture_region(coords).size / 2);
							encompassing_rect.expand_to(center + atlas_source->get_tile_texture_region(coords).size / 2);
						}
					}
				}

				Vector2 scale = thumbnail_size2 / MAX(encompassing_rect.size.x, encompassing_rect.size.y);
				tile_map_layer->set_scale(scale);
				tile_map_layer->set_position(-(scale * encompassing_rect.get_center()) + thumbnail_size2 / 2);

				// Add the viewport at the last moment to avoid rendering too early.
				member_callable((Entity *)EditorNode::get_singleton(), &Entity::add_child).call_deferred(viewport, false, Entity::INTERNAL_MODE_DISABLED);

				RS::get_singleton()->connect(CACHED_NAME("frame_pre_draw"), member_callable(this, &TilesEditorUtils::_preview_frame_started), Object::CONNECT_ONE_SHOT);

				pattern_preview_done.wait();

				Ref<Image> image = viewport->get_texture()->get_image();

				// Find the index for the given pattern. TODO: optimize.
				item.callback.call(item.pattern, ImageTexture::create_from_image(image));

				viewport->queue_destroy();
			}
		}
	}
	pattern_thread_exited.set();
}

void TilesEditorUtils::queue_pattern_preview(Ref<TileSet> in_tile_set, Ref<TileMapPattern> in_pattern, Callable in_callback) {
	RETURN_IF(in_tile_set.is_null());
	RETURN_IF(in_pattern.is_null());
	{
		MutexLock lock(pattern_preview_mutex);
		pattern_preview_queue.push_back({ in_tile_set, in_pattern, in_callback });
	}
	pattern_preview_sem.post();
}

void TilesEditorUtils::set_sources_lists_current(int in_current) {
	atlas_sources_lists_current = in_current;
}

void TilesEditorUtils::synchronize_sources_list(Object *in_current_list, Object *in_current_sort_button) {
	ItemList *item_list = Object::cast_to<ItemList>(in_current_list);
	MenuButton *sorting_button = Object::cast_to<MenuButton>(in_current_sort_button);
	RETURN_IF_NULL(item_list);
	RETURN_IF_NULL(sorting_button);

	if (sorting_button->is_visible_in_stage()) {
		for (int i = 0; i != SOURCE_SORT_MAX; i++) {
			sorting_button->get_popup()->set_item_checked(i, (i == (int)source_sort));
		}
	}

	if (item_list->is_visible_in_stage()) {
		// Make sure the selection is not overwritten after sorting.
		int atlas_sources_lists_current_mem = atlas_sources_lists_current;
		item_list->emit_signal(CACHED_NAME("sort_request"));
		atlas_sources_lists_current = atlas_sources_lists_current_mem;

		if (atlas_sources_lists_current < 0 || atlas_sources_lists_current >= item_list->get_item_count()) {
			item_list->deselect_all();
		} else {
			item_list->set_current(atlas_sources_lists_current);
			item_list->ensure_current_is_visible();
			item_list->emit_signal(SCENE_NAME(item_selected), atlas_sources_lists_current);
		}
	}
}

void TilesEditorUtils::set_atlas_view_transform(float in_zoom, Vector2 in_scroll) {
	atlas_view_zoom = in_zoom;
	atlas_view_scroll = in_scroll;
}

void TilesEditorUtils::synchronize_atlas_view(Object *in_current) {
	TileAtlasView *tile_atlas_view = Object::cast_to<TileAtlasView>(in_current);
	RETURN_IF_NULL(tile_atlas_view);

	if (tile_atlas_view->is_visible_in_stage()) {
		tile_atlas_view->set_transform(atlas_view_zoom, atlas_view_scroll);
	}
}

void TilesEditorUtils::set_sorting_option(int in_option) {
	source_sort = in_option;
}

List<int> TilesEditorUtils::get_sorted_sources(const Ref<TileSet> in_tile_set) const {
	SourceNameComparator::tile_set = in_tile_set;
	List<int> source_ids;

	for (int i = 0; i < in_tile_set->get_source_count(); i++) {
		source_ids.push_back(in_tile_set->get_source_id(i));
	}

	switch (source_sort) {
		case SOURCE_SORT_ID_REVERSE:
			// Already sorted.
			source_ids.reverse();
			break;
		case SOURCE_SORT_NAME:
			source_ids.sort_custom<SourceNameComparator>();
			break;
		case SOURCE_SORT_NAME_REVERSE:
			source_ids.sort_custom<SourceNameComparator>();
			source_ids.reverse();
			break;
		default: // SOURCE_SORT_ID
			break;
	}

	SourceNameComparator::tile_set.unref();
	return source_ids;
}

Ref<TileSet> TilesEditorUtils::SourceNameComparator::tile_set;

bool TilesEditorUtils::SourceNameComparator::operator()(const int &in_a_arg, const int &in_b_arg) const {
	String name_a;
	String name_b;

	{
		TileSetSource *source = *tile_set->get_source(in_a_arg);

		if (!source->get_name().is_empty()) {
			name_a = source->get_name();
		}

		TileSetAtlasSource *atlas_source = Object::cast_to<TileSetAtlasSource>(source);
		if (atlas_source) {
			Ref<Texture2D> texture = atlas_source->get_texture();
			if (name_a.is_empty() && texture.is_valid()) {
				name_a = texture->get_path().get_file();
			}
		}

		if (name_a.is_empty()) {
			name_a = itos(in_a_arg);
		}
	}

	{
		TileSetSource *source = *tile_set->get_source(in_b_arg);

		if (!source->get_name().is_empty()) {
			name_b = source->get_name();
		}

		TileSetAtlasSource *atlas_source = Object::cast_to<TileSetAtlasSource>(source);
		if (atlas_source) {
			Ref<Texture2D> texture = atlas_source->get_texture();
			if (name_b.is_empty() && texture.is_valid()) {
				name_b = texture->get_path().get_file();
			}
		}

		if (name_b.is_empty()) {
			name_b = itos(in_b_arg);
		}
	}

	return NaturalNoCaseComparator()(name_a, name_b);
}

void TilesEditorUtils::display_tile_set_editor_panel() {
	tile_set_plugin_singleton->make_visible(true);
}

void TilesEditorUtils::draw_selection_rect(CanvasItem *in_ci, const Rect2 &in_rect_arg, const Color &in_color) {
	Ref<Texture2D> selection_texture = EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("TileSelection"), EditorStringName(EditorIcons));

	real_t scale = in_ci->get_global_transform().get_scale().x * 0.5;
	in_ci->draw_set_transform(in_rect_arg.position, 0, Vector2(1, 1) / scale);
	RS::get_singleton()->canvas_item_add_nine_patch(
			in_ci->get_canvas_item(), Rect2(Vector2(), in_rect_arg.size * scale), Rect2(), selection_texture->get_rid(),
			Vector2(2, 2), Vector2(2, 2), RenderingSystemEnums::NINE_PATCH_STRETCH, RenderingSystemEnums::NINE_PATCH_STRETCH, false, in_color);
	in_ci->draw_set_transform_matrix(Transform2D());
}

TilesEditorUtils::TilesEditorUtils() {
	singleton = this;
	// Pattern preview generation thread.
	pattern_preview_thread.start(_thread_func, this);

	ED_SHORTCUT("tiles_editor/cut", TTRC("Cut"), KeyModifierMask::CMD_OR_CTRL | Key::X);
	ED_SHORTCUT("tiles_editor/copy", TTRC("Copy"), KeyModifierMask::CMD_OR_CTRL | Key::C);
	ED_SHORTCUT("tiles_editor/paste", TTRC("Paste"), KeyModifierMask::CMD_OR_CTRL | Key::V);
	ED_SHORTCUT("tiles_editor/cancel", TTRC("Cancel"), Key::ESCAPE);
	ED_SHORTCUT("tiles_editor/delete", TTRC("Delete"), Key::KEY_DELETE);

	ED_SHORTCUT("tiles_editor/paint_tool", TTRC("Paint Tool"), Key::D);
	ED_SHORTCUT("tiles_editor/line_tool", TTRC("Line Tool"), Key::L);
	ED_SHORTCUT("tiles_editor/rect_tool", TTRC("Rect Tool"), Key::R);
	ED_SHORTCUT("tiles_editor/bucket_tool", TTRC("Bucket Tool"), Key::B);
	ED_SHORTCUT("tiles_editor/eraser", TTRC("Eraser Tool"), Key::E);
	ED_SHORTCUT("tiles_editor/picker", TTRC("Picker Tool"), Key::P);
}

TilesEditorUtils::~TilesEditorUtils() {
	if (pattern_preview_thread.is_started()) {
		pattern_thread_exit.set();
		pattern_preview_sem.post();
		while (!pattern_thread_exited.is_set()) {
			OS::get_singleton()->delay_usec(10000);
			RenderingSystem::get_singleton()->sync(); //sync pending stuff, as thread may be blocked on visual server
		}
		pattern_preview_thread.wait_to_finish();
	}
	singleton = nullptr;
}

String TileSetSourceItemList::get_tooltip(const Point2 &in_pos_arg) const {
	int idx = get_item_at_position(in_pos_arg);
	if (tile_set.is_null() || idx == -1) {
		return ItemList::get_tooltip(in_pos_arg);
	}
	idx = get_item_metadata(idx);

	Ref<TileSetAtlasSource> atlas = tile_set->get_source(idx);
	if (atlas.is_valid() && atlas->get_texture().is_valid()) {
		return vformat(TTR("Source ID: %d\nTexture path: %s"), idx, atlas->get_texture()->get_path());
	}
	return vformat(TTR("Source ID: %d"), idx);
}

TileSetSourceItemList::TileSetSourceItemList() {
	set_fixed_icon_size(Size2(60, 60) * EDSCALE);
	set_h_size_flags(SIZE_EXPAND_FILL);
	set_v_size_flags(SIZE_EXPAND_FILL);
	set_stretch_ratio(0.25);
	set_custom_minimum_size(Size2(70, 0) * EDSCALE);
	set_theme_type_variation("ItemListSecondary");
	set_texture_filter(TEXTURE_FILTER_NEAREST);
	set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	add_user_signal(MethodInfo("sort_request"));
}

void TileMapEditorPlugin::_tile_map_layer_changed() {
	if (tile_map_changed_needs_update) {
		return;
	}
	tile_map_changed_needs_update = true;
	member_callable(this, &TileMapEditorPlugin::_update_tile_map).call_deferred();
}

void TileMapEditorPlugin::_update_tile_map() {
	TileMapLayer *edited_layer = ObjectRegistry::get_instance<TileMapLayer>(tile_map_layer_id);
	if (edited_layer) {
		Ref<TileSet> tile_set = edited_layer->get_tile_set();
		if (tile_set.is_valid() && tile_set_id != tile_set->get_instance_id()) {
			tile_set_plugin_singleton->edit(tile_set.ptr());
			tile_set_plugin_singleton->make_visible(true);
			tile_set_id = tile_set->get_instance_id();
		} else if (tile_set.is_null()) {
			tile_set_plugin_singleton->edit(nullptr);
			tile_set_plugin_singleton->make_visible(false);
			tile_set_id = ObjectID();
		}
	}
	tile_map_changed_needs_update = false;
}

void TileMapEditorPlugin::_edit_tile_map_layer(TileMapLayer *in_tile_map_layer) {
	RETURN_IF_NULL(in_tile_map_layer);

	editor->edit(in_tile_map_layer);

	// Update the object IDs.
	tile_map_layer_id = in_tile_map_layer->get_instance_id();
	in_tile_map_layer->connect(CoreStringName(changed), member_callable(this, &TileMapEditorPlugin::_tile_map_layer_changed));

	// Update the edited tileset.
	Ref<TileSet> tile_set = in_tile_map_layer->get_tile_set();
	if (tile_set.is_valid()) {
		tile_set_plugin_singleton->edit(tile_set.ptr());
		tile_set_plugin_singleton->open_editor();
		tile_set_id = tile_set->get_instance_id();
	} else {
		tile_set_plugin_singleton->edit(nullptr);
		tile_set_plugin_singleton->make_visible(false);
	}
}

void TileMapEditorPlugin::_notification(int in_notification) {
	if (in_notification == NOTIFICATION_EXIT_STAGE) {
		get_stage()->queue_delete(TilesEditorUtils::get_singleton());
	}
}

void TileMapEditorPlugin::edit(Object *in_object) {
	TileMapLayer *edited_layer = ObjectRegistry::get_instance<TileMapLayer>(tile_map_layer_id);
	if (edited_layer) {
		edited_layer->disconnect(CoreStringName(changed), member_callable(this, &TileMapEditorPlugin::_tile_map_layer_changed));
	}

	tile_map_layer_id = ObjectID();
	tile_set_id = ObjectID();

	TileMapLayer *tile_map_layer = Object::cast_to<TileMapLayer>(in_object);
	MultiEntityEdit *multi_node_edit = Object::cast_to<MultiEntityEdit>(in_object);
	if (tile_map_layer) {
		_edit_tile_map_layer(tile_map_layer);
	} else if (multi_node_edit) {
		editor->edit(multi_node_edit);
	} else {
		editor->edit(nullptr);
	}
}

bool TileMapEditorPlugin::handles(Object *in_object) const {
	MultiEntityEdit *multi_node_edit = Object::cast_to<MultiEntityEdit>(in_object);
	Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	if (multi_node_edit && edited_scene) {
		bool only_tile_map_layers = true;
		for (int i = 0; i < multi_node_edit->get_entity_count(); i++) {
			if (!Object::cast_to<TileMapLayer>(edited_scene->get_entity(multi_node_edit->get_entity(i)))) {
				only_tile_map_layers = false;
				break;
			}
		}
		return only_tile_map_layers;
	}
	return Object::cast_to<TileMapLayer>(in_object) != nullptr;
}

void TileMapEditorPlugin::make_visible(bool in_visible) {
	if (in_visible) {
		editor->make_visible();
	} else {
		editor->close();
		TileSetEditor::get_singleton()->close();
	}
}

bool TileMapEditorPlugin::forward_canvas_gui_input(const Ref<InputEvent> &in_event) {
	return editor->forward_canvas_gui_input(in_event);
}

void TileMapEditorPlugin::forward_canvas_draw_over_viewport(Control *in_overlay) {
	editor->forward_canvas_draw_over_viewport(in_overlay);
}

bool TileMapEditorPlugin::is_editor_visible() const {
	return editor->is_visible_in_stage();
}

TileMapEditorPlugin::TileMapEditorPlugin() {
	if (!TilesEditorUtils::get_singleton()) {
		heap_new(TilesEditorUtils);
	}
	tile_map_plugin_singleton = this;

	editor = heap_new(TileMapLayerEditor);
	editor->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	editor->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	editor->set_custom_minimum_size(Size2(0, 200) * EDSCALE);
	editor->hide();

	EditorDockManager::get_singleton()->add_dock(editor);
	editor->close();
}

TileMapEditorPlugin::~TileMapEditorPlugin() {
	tile_map_plugin_singleton = nullptr;
}

void TileSetEditorPlugin::edit(Object *in_object) {
	editor->edit(Ref<TileSet>(in_object));
	if (in_object) {
		edited_tileset = in_object->get_instance_id();
	} else {
		edited_tileset = ObjectID();
	}
}

bool TileSetEditorPlugin::handles(Object *in_object) const {
	return Object::cast_to<TileSet>(in_object) != nullptr;
}

void TileSetEditorPlugin::make_visible(bool in_visible) {
	if (in_visible) {
		editor->make_visible();
	} else {
		editor->close();
	}
}

void TileSetEditorPlugin::open_editor() {
	editor->open();
}

ObjectID TileSetEditorPlugin::get_edited_tileset() const {
	return edited_tileset;
}

TileSetEditorPlugin::TileSetEditorPlugin() {
	if (!TilesEditorUtils::get_singleton()) {
		heap_new(TilesEditorUtils);
	}
	tile_set_plugin_singleton = this;

	editor = heap_new(TileSetEditor);
	editor->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	editor->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	editor->set_custom_minimum_size(Size2(0, 200) * EDSCALE);
	editor->hide();

	EditorDockManager::get_singleton()->add_dock(editor);
	editor->close();
}

TileSetEditorPlugin::~TileSetEditorPlugin() {
	tile_set_plugin_singleton = nullptr;
}
