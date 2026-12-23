/**************************************************************************/
/*  editor_node_drag_drop.cpp                                             */

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/image.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/resources/image_texture.h"
#include "scene/ui/control.h"
#include "scene/ui/texture_rect.h"

namespace {
constexpr int MAX_DRAG_ROWS = 6;
constexpr int DRAG_THUMBNAIL_SIZE = 48;

Label *new_drag_label(const String &in_text) {
	Label *label = heap_new(Label);
	label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	label->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
	label->set_text(in_text);
	return label;
}

String drag_label_text(const Ref<Resource> &in_res) {
	const String path = in_res->get_path();
	if (path.is_resource_file()) {
		return path.get_file();
	}
	return in_res->get_name().is_empty() ? in_res->get_class() : in_res->get_name();
}

Control *new_drag_row(const String &in_path, const Ref<Texture2D> &in_folder_icon, const Ref<Texture2D> &in_file_icon) {
	const bool is_folder = in_path.ends_with("/");

	TextureRect *icon = heap_new(TextureRect);
	icon->set_texture(is_folder ? in_folder_icon : in_file_icon);
	icon->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	icon->set_size(Size2(16, 16));

	HBoxContainer *row = heap_new(HBoxContainer);
	row->add_child(icon);
	row->add_child(new_drag_label(is_folder ? in_path.substr(0, in_path.length() - 1).get_file() : in_path.get_file()));
	return row;
}

String more_items_text(int in_count, bool in_has_files, bool in_has_folders) {
	if (in_has_files && in_has_folders) {
		return vformat(TTR("%d more files or folders"), in_count);
	}
	return vformat(in_has_folders ? TTR("%d more folders") : TTR("%d more files"), in_count);
}

// Returns false when the folder cannot be opened.
bool list_folder(const String &in_folder, Vector<String> &out_children) {
	Ref<DirAccess> folder = DirAccess::open(in_folder);
	RETURN_VALUE_IF(folder.is_null(), false);

	folder->list_dir_begin();
	for (String name = folder->get_next(); !name.is_empty(); name = folder->get_next()) {
		if (name != "." && name != "..") {
			out_children.push_back(in_folder.path_join(name));
		}
	}
	return true;
}
} // namespace

Dictionary EditorNode::drag_resource(const Ref<Resource> &in_res, Control *in_from) {
	Ref<Texture2D> preview;
	const Ref<Texture2D> big_thumbnail = theme->get_icon(CACHED_NAME("FileBigThumb"), EditorStringName(EditorIcons));
	if (big_thumbnail.is_valid()) {
		Ref<Image> image = big_thumbnail->get_image();
		image = image->duplicate();
		image->resize(DRAG_THUMBNAIL_SIZE, DRAG_THUMBNAIL_SIZE);
		preview = ImageTexture::create_from_image(image);
	}

	TextureRect *thumbnail = heap_new(TextureRect);
	thumbnail->set_texture(preview);
	Label *label = new_drag_label(drag_label_text(in_res));

	Control *holder = heap_new(Control);
	holder->add_child(thumbnail);
	holder->add_child(label);
	in_from->set_drag_preview(holder); // The preview is only used once it enters the scene.

	// The label sits centered under the thumbnail.
	if (preview.is_valid()) {
		label->set_position(Point2((preview->get_width() - label->get_minimum_size().width) / 2, preview->get_height()));
	}

	Dictionary payload;
	payload["type"] = "resource";
	payload["resource"] = in_res;
	payload["from"] = in_from;
	return payload;
}

Dictionary EditorNode::drag_files_and_dirs(const Vector<String> &in_paths, Control *in_from) {
	bool has_folders = false;
	bool has_files = false;
	for (const String &path : in_paths) {
		const bool is_folder = path.ends_with("/");
		has_folders = has_folders || is_folder;
		has_files = has_files || !is_folder;
	}

	// A last row that would only say "1 more file" lists that file instead.
	const int listed = in_paths.size() > MAX_DRAG_ROWS ? MAX_DRAG_ROWS - 1 : in_paths.size();
	const Ref<Texture2D> folder_icon = theme->get_icon(CACHED_NAME("Folder"), EditorStringName(EditorIcons));
	const Ref<Texture2D> file_icon = theme->get_icon(CACHED_NAME("File"), EditorStringName(EditorIcons));

	VBoxContainer *rows = heap_new(VBoxContainer);
	for (int i = 0; i < listed; i++) {
		rows->add_child(new_drag_row(in_paths[i], folder_icon, file_icon));
	}
	if (in_paths.size() > listed) {
		Label *more = heap_new(Label);
		more->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
		more->set_text(more_items_text(in_paths.size() - listed, has_files, has_folders));
		rows->add_child(more);
	}
	in_from->set_drag_preview(rows);

	Dictionary payload;
	payload["type"] = has_folders ? "files_and_dirs" : "files";
	payload["files"] = in_paths;
	payload["from"] = in_from;
	return payload;
}

void EditorNode::_dropped_files(const Vector<String> &in_files_arg) {
	FileSystemDock *dock = FileSystemDock::get_singleton();
	String target = dock->get_folder_path_at_mouse_position();
	if (target.is_empty()) {
		target = dock->get_current_directory();
	}

	_add_dropped_files_recursive(in_files_arg, ProjectSettings::get_singleton()->globalize_path(target));
	EditorFileSystem::get_singleton()->scan_changes();
}

void EditorNode::_add_dropped_files_recursive(const Vector<String> &in_files_arg, String to_path) {
	Ref<DirAccess> disk = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	RETURN_IF(disk.is_null());

	for (const String &source : in_files_arg) {
		const String target = to_path.path_join(source.get_file());
		if (!disk->dir_exists(source)) {
			disk->copy(source, target);
			continue;
		}

		Vector<String> children;
		RETURN_IF(!list_folder(source, children));
		// An empty folder is not copied.
		if (children.is_empty()) {
			continue;
		}
		disk->make_dir(target);
		_add_dropped_files_recursive(children, target);
	}
}
