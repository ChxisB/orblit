/**************************************************************************/
/*  script_editor_debugger_memory.cpp                                     */

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "editor/debugger/debugger_text.h"
#include "editor/debugger/editor_performance_profiler.h"
#include "editor/debugger/editor_profiler.h"
#include "editor/debugger/script_editor_debugger.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/tab_container.h"
#include "scene/ui/texture_rect.h"
#include "scene/ui/tree.h"
#include "startup/performance.h"
#include "systems/debugger/systems_debugger.h"

namespace {

// The class itself, or its nearest ancestor up to Resource that has an icon.
StringName icon_class(const Control *in_owner, const String &in_type) {
	if (in_owner->has_theme_icon(in_type, EditorStringName(EditorIcons))) {
		return in_type;
	}
	StringName base = in_type;
	while (base != "Resource" && base != "") {
		base = ClassRegistry::get_parent_class(base);
		if (in_owner->has_theme_icon(base, EditorStringName(EditorIcons))) {
			return base;
		}
	}
	return in_type;
}

// The file behind the selected row, or nothing when no file is there.
String selected_resource_file(const Tree *in_tree) {
	const TreeItem *row = in_tree->get_selected();
	if (!row) {
		return String();
	}
	const String path = row->get_text(0);
	return !path.is_empty() && FileAccess::exists(path) ? path : String();
}

} // namespace

void ScriptEditorDebugger::_build_memory_tab() {
	VBoxContainer *page = heap_new(VBoxContainer);
	page->set_name(TTRC("Video RAM"));
	_build_memory_header(page);

	memory.frame = heap_new(MarginContainer);
	memory.frame->set_theme_type_variation("NoBorderHorizontal");
	memory.frame->set_v_size_flags(SIZE_EXPAND_FILL);
	page->add_child(memory.frame);

	Tree *tree = heap_new(Tree);
	memory.tree = tree;
	tree->set_columns(4);
	tree->set_column_titles_visible(true);
	tree->set_column_title(0, TTRC("Resource Path"));
	tree->set_column_expand(0, true);
	// The path takes what these leave.
	const struct {
		const char *title;
		int width;
	} fixed_columns[] = { { TTRC("Type"), 100 }, { TTRC("Format"), 150 }, { TTRC("Usage"), 80 } };
	int column = 1;
	for (const auto &fixed : fixed_columns) {
		tree->set_column_expand(column, false);
		tree->set_column_title(column, fixed.title);
		tree->set_column_custom_minimum_width(column, fixed.width * EDSCALE);
		column++;
	}
	tree->set_hide_root(true);
	tree->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_BOTTOM);
	memory.frame->add_child(tree);
	tree->set_allow_rmb_select(true);
	tree->connect("item_activated", member_callable(this, &ScriptEditorDebugger::_vmem_item_activated));
	tree->connect("item_mouse_selected", member_callable(this, &ScriptEditorDebugger::_vmem_tree_rmb_selected));
	tabs->add_child(page);

	_build_memory_menu();
}

void ScriptEditorDebugger::_build_memory_header(Control *in_parent) {
	HBoxContainer *header = heap_new(HBoxContainer);

	Label *title = heap_new(Label(TTRC("List of Video Memory Usage by Resource:")));
	title->set_theme_type_variation("HeaderSmall");
	header->add_child(title);

	memory.notice = heap_new(TextureRect);
	memory.notice->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	memory.notice->set_h_size_flags(SIZE_SHRINK_CENTER);
	memory.notice->set_visible(true);
	memory.notice->set_tooltip_text(TTRC(R"(Notice:
This tool only reports memory allocations tracked by the engine.
Therefore, total VRAM usage is inaccurate compared to what the Monitors tab or external tools can report.
Instead, use the monitors tab to obtain more precise VRAM usage.

- Buffer Memory (e.g. GPUParticles) is not tracked.
- Meshes are not tracked in the Compatibility renderer.)"));
	header->add_child(memory.notice);

	// Everything after this sits on the right.
	Control *spacer = heap_new(Control);
	spacer->set_h_size_flags(SIZE_EXPAND_FILL);
	header->add_child(spacer);

	header->add_child(heap_new(Label(TTRC("Total:"))));
	memory.total = heap_new(LineEdit);
	memory.total->set_editable(false);
	memory.total->set_accessibility_name(TTRC("Video RAM Total"));
	memory.total->set_custom_minimum_size(Size2(100, 0) * EDSCALE);
	header->add_child(memory.total);

	memory.refresh = heap_new(Button);
	memory.refresh->set_accessibility_name(TTRC("Refresh Video RAM"));
	memory.refresh->set_theme_type_variation(SCENE_NAME(FlatButton));
	memory.refresh->connect(SCENE_NAME(pressed), member_callable(this, &ScriptEditorDebugger::_video_mem_request));
	header->add_child(memory.refresh);

	memory.save = heap_new(Button);
	memory.save->set_theme_type_variation(SCENE_NAME(FlatButton));
	memory.save->set_tooltip_text(TTRC("Export list to a CSV file"));
	memory.save->connect(SCENE_NAME(pressed), member_callable(this, &ScriptEditorDebugger::_video_mem_export));
	header->add_child(memory.save);

	in_parent->add_child(header);
}

void ScriptEditorDebugger::_build_memory_menu() {
	memory.menu = heap_new(PopupMenu);
	memory.menu->connect(SCENE_NAME(id_pressed), member_callable(this, &ScriptEditorDebugger::_vmem_item_menu_id_pressed));
	memory.menu->add_item(TTRC("Show in FileSystem"), VMEM_MENU_SHOW_IN_FILESYSTEM);
	memory.menu->add_item(OS::get_singleton()->get_platform_string(OS::PLATFORM_STRING_FILE_MANAGER_SHOW), VMEM_MENU_SHOW_IN_EXPLORER);
	memory.menu->add_item(TTRC("View Owners..."), VMEM_MENU_OWNERS);
	add_child(memory.menu);
}

void ScriptEditorDebugger::_theme_memory_tab() {
	memory.notice->set_texture(get_editor_theme_icon(CACHED_NAME("NodeInfo")));
	memory.refresh->set_button_icon(get_editor_theme_icon(CACHED_NAME("Reload")));
	memory.save->set_button_icon(get_editor_theme_icon(CACHED_NAME("Save")));
	memory.menu->set_item_icon(VMEM_MENU_SHOW_IN_FILESYSTEM, get_editor_theme_icon(CACHED_NAME("ShowInFileSystem")));
	memory.menu->set_item_icon(VMEM_MENU_SHOW_IN_EXPLORER, get_editor_theme_icon(CACHED_NAME("Filesystem")));
}

void ScriptEditorDebugger::_msg_servers_memory_usage(uint64_t in_thread_id, const Array &in_data_arg) {
	memory.tree->clear();
	TreeItem *root = memory.tree->create_item();
	SystemsDebugger::ResourceUsage usage;
	usage.deserialize(in_data_arg);

	uint64_t total = 0;
	for (const SystemsDebugger::ResourceInfo &info : usage.infos) {
		TreeItem *row = memory.tree->create_item(root);
		const int bytes = info.vram;
		row->set_text(0, info.path);
		row->set_text(1, info.type);
		row->set_text(2, info.format);
		row->set_text(3, String::humanize_size(bytes));
		row->set_icon(0, get_editor_theme_icon(icon_class(this, info.type)));
		total += bytes;
	}

	memory.total->set_tooltip_text(TTR("Bytes:") + " " + itos(total));
	memory.total->set_text(String::humanize_size(total));
}

void ScriptEditorDebugger::_video_mem_request() {
	_put_msg("servers:memory", Array());
}

void ScriptEditorDebugger::_video_mem_export() {
	file_dialog->clear_filters();
	_ask_where_to_save(SAVE_VRAM_CSV);
}

void ScriptEditorDebugger::_export_csv() {
	_ask_where_to_save(SAVE_MONITORS_CSV);
}

void ScriptEditorDebugger::_ask_where_to_save(FileDialogPurpose in_purpose) {
	file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	file_dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
	file_dialog_purpose = in_purpose;
	file_dialog->popup_file_dialog();
}

void ScriptEditorDebugger::_file_selected(const String &in_file) {
	Error err;
	const Ref<FileAccess> file = FileAccess::open(in_file, FileAccess::WRITE, &err);
	if (err != OK) {
		PRINT_ERROR("Failed to open " + in_file);
		return;
	}
	if (file_dialog_purpose == SAVE_VRAM_CSV) {
		_write_memory_csv(file);
	} else {
		_write_monitors_csv(file);
	}
}

// The monitors' history, newest first, then the profiler's table.
void ScriptEditorDebugger::_write_monitors_csv(const Ref<FileAccess> &in_file) {
	Vector<String> row;
	row.resize(Performance::MONITOR_MAX);
	DebuggerText::MonitorCursors cursors;
	cursors.resize(Performance::MONITOR_MAX);
	for (int i = 0; i < Performance::MONITOR_MAX; i++) {
		const String name = Performance::get_singleton()->get_monitor_name(Performance::Monitor(i));
		row.write[i] = name;
		cursors.write[i] = performance_profiler->get_monitor_data(name)->back();
	}
	in_file->store_csv_line(row);

	while (DebuggerText::has_samples(cursors)) {
		DebuggerText::take_monitor_row(cursors, row);
		in_file->store_csv_line(row);
	}
	in_file->store_string("\n");

	for (const Vector<String> &line : profiler->get_data_as_csv()) {
		in_file->store_csv_line(line);
	}
}

void ScriptEditorDebugger::_write_memory_csv(const Ref<FileAccess> &in_file) {
	Vector<String> row;
	row.resize(memory.tree->get_columns());
	for (int i = 0; i < row.size(); i++) {
		row.write[i] = memory.tree->get_column_title(i);
	}
	in_file->store_csv_line(row);

	const TreeItem *root = memory.tree->get_root();
	for (const TreeItem *item = root ? root->get_first_child() : nullptr; item; item = item->get_next()) {
		for (int i = 0; i < row.size(); i++) {
			row.write[i] = item->get_text(i);
		}
		in_file->store_csv_line(row);
	}
}

void ScriptEditorDebugger::_vmem_item_activated() {
	const String path = selected_resource_file(memory.tree);
	if (!path.is_empty()) {
		FileSystemDock::get_singleton()->navigate_to_path(path);
	}
}

void ScriptEditorDebugger::_vmem_tree_rmb_selected(const Vector2 &in_pos_arg, MouseButton in_button) {
	if (in_button != MouseButton::RIGHT || selected_resource_file(memory.tree).is_empty()) {
		return;
	}
	memory.menu->set_position(memory.tree->get_screen_position() + in_pos_arg);
	memory.menu->popup();
}

void ScriptEditorDebugger::_vmem_item_menu_id_pressed(int in_option) {
	const TreeItem *item = memory.tree->get_selected();
	if (!item) {
		return;
	}

	const String path = item->get_text(0);
	switch (in_option) {
		case VMEM_MENU_SHOW_IN_FILESYSTEM: {
			FileSystemDock::get_singleton()->navigate_to_path(path);
		} break;
		case VMEM_MENU_SHOW_IN_EXPLORER: {
			OS::get_singleton()->shell_show_in_file_manager(ProjectSettings::get_singleton()->globalize_path(path), true);
		} break;
		case VMEM_MENU_OWNERS: {
			FileSystemDock::get_owners_dialog()->show(path);
		} break;
	}
}
