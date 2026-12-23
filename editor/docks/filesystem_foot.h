/**************************************************************************/
/*  filesystem_foot.h                                                     */

#pragma once

#include "scene/ui/box_container.h"

class Button;
class Label;
class TextureRect;
class Texture2D;

// The strip under the files. It names the picked one, hands over its path and counts the folder.
class FileSystemFoot final : public HBoxContainer {
	ORBLIT_CLASS(FileSystemFoot, HBoxContainer);

	Control *file_box = nullptr;
	TextureRect *icon = nullptr;
	Label *name = nullptr;
	Label *detail = nullptr;
	Label *path = nullptr;
	Button *copy_button = nullptr;
	Label *count = nullptr;
	String file_path;

	void _build_file_box();
	void _copy_path();
	void _restyle();
	void _fit();

protected:
	void _notification(int in_what);

public:
	// An empty path leaves only the count.
	void set_file(const String &in_path, const String &in_kind, const Ref<Texture2D> &in_icon = Ref<Texture2D>());
	void set_item_count(int in_count);

	FileSystemFoot();
};
