/**************************************************************************/
/*  tiles_editor_plugin.h                                                 */

#pragma once

#include "tile_map_layer_editor.h"
#include "tile_set_editor.h"

#include "core/os/semaphore.h"
#include "editor/plugins/editor_plugin.h"

class TilesEditorUtils : public Object {
	ORBLIT_CLASS(TilesEditorUtils, Object);

	static TilesEditorUtils *singleton;

public:
	enum SourceSortOption {
		SOURCE_SORT_ID = 0,
		SOURCE_SORT_ID_REVERSE,
		SOURCE_SORT_NAME,
		SOURCE_SORT_NAME_REVERSE,
		SOURCE_SORT_MAX
	};

private:
	// For synchronization.
	int atlas_sources_lists_current = 0;
	float atlas_view_zoom = 1.0;
	Vector2 atlas_view_scroll;

	// Source sorting.
	int source_sort = SOURCE_SORT_ID;

	struct SourceNameComparator {
		static Ref<TileSet> tile_set;
		bool operator()(const int &in_a_arg, const int &in_b_arg) const;
	};

	// Patterns preview generation.
	struct QueueItem {
		Ref<TileSet> tile_set;
		Ref<TileMapPattern> pattern;
		Callable callback;
	};
	List<QueueItem> pattern_preview_queue;
	Mutex pattern_preview_mutex;
	Semaphore pattern_preview_sem;
	Thread pattern_preview_thread;
	SafeFlag pattern_thread_exit;
	SafeFlag pattern_thread_exited;
	Semaphore pattern_preview_done;
	void _preview_frame_started();
	void _pattern_preview_done();
	static void _thread_func(void *ud);
	void _thread();

public:
	_FORCE_INLINE_ static TilesEditorUtils *get_singleton() { return singleton; }

	// Pattern preview API.
	void queue_pattern_preview(Ref<TileSet> in_tile_set, Ref<TileMapPattern> in_pattern, Callable in_callback);

	// To synchronize the atlas sources lists.
	void set_sources_lists_current(int in_current);
	void synchronize_sources_list(Object *in_current_list, Object *in_current_sort_button);

	void set_atlas_view_transform(float in_zoom, Vector2 in_scroll);
	void synchronize_atlas_view(Object *in_current);

	// Sorting.
	void set_sorting_option(int in_option);
	List<int> get_sorted_sources(const Ref<TileSet> in_tile_set) const;

	// Misc.
	void display_tile_set_editor_panel();

	static void draw_selection_rect(CanvasItem *in_ci, const Rect2 &in_rect_arg, const Color &in_color = Color(1.0, 1.0, 1.0));

	TilesEditorUtils();
	~TilesEditorUtils();
};

class TileSetSourceItemList : public ItemList {
	ORBLIT_CLASS(TileSetSourceItemList, ItemList);

public:
	Ref<TileSet> tile_set;

	virtual String get_tooltip(const Point2 &in_pos_arg) const override;

	TileSetSourceItemList();
};

class TileMapEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(TileMapEditorPlugin, EditorPlugin);

	TileMapLayerEditor *editor = nullptr;
	ObjectID tile_map_layer_id;

	bool tile_map_changed_needs_update = false;
	ObjectID tile_set_id; // The TileSet associated with the TileMap.

	void _tile_map_layer_changed();
	void _update_tile_map();

	void _edit_tile_map_layer(TileMapLayer *in_tile_map_layer);

protected:
	void _notification(int in_notification);

public:
	virtual void edit(Object *in_object) override;
	virtual bool handles(Object *in_object) const override;
	virtual void make_visible(bool in_visible) override;

	virtual bool forward_canvas_gui_input(const Ref<InputEvent> &in_event) override;
	virtual void forward_canvas_draw_over_viewport(Control *in_overlay) override;

	bool is_editor_visible() const;

	TileMapEditorPlugin();
	~TileMapEditorPlugin();
};

class TileSetEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(TileSetEditorPlugin, EditorPlugin);

	TileSetEditor *editor = nullptr;

	ObjectID edited_tileset;

public:
	virtual void edit(Object *in_object) override;
	virtual bool handles(Object *in_object) const override;
	virtual void make_visible(bool in_visible) override;
	void open_editor();

	ObjectID get_edited_tileset() const;

	TileSetEditorPlugin();
	~TileSetEditorPlugin();
};
