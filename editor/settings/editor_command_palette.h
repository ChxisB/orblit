/**************************************************************************/
/*  editor_command_palette.h                                              */

#pragma once

#include "scene/ui/dialogs.h"

class FilterLineEdit;
class Shortcut;
class Tree;

class EditorCommandPalette : public ConfirmationDialog {
	ORBLIT_CLASS(EditorCommandPalette, ConfirmationDialog);

	static EditorCommandPalette *singleton;
	FilterLineEdit *command_search_box = nullptr;
	Tree *search_options = nullptr;

	struct Command {
		Callable callable;
		String name;
		Ref<Shortcut> shortcut;
		String shortcut_text;
		int last_used = 0; // Store time as int, because doubles have problems with text serialization.
	};

	struct CommandEntry {
		String key_name;
		String display_name;
		String shortcut_text;
		int last_used = 0;
		float score = 0;
	};

	struct CommandEntryComparator {
		_FORCE_INLINE_ bool operator()(const CommandEntry &A, const CommandEntry &B) const {
			return A.score > B.score;
		}
	};

	struct CommandHistoryComparator {
		_FORCE_INLINE_ bool operator()(const CommandEntry &A, const CommandEntry &B) const {
			if (A.last_used == B.last_used) {
				return A.display_name < B.display_name;
			} else {
				return A.last_used > B.last_used;
			}
		}
	};

	HashMap<String, Command> commands;
	HashMap<String, Pair<String, Ref<Shortcut>>> unregistered_shortcuts;

	void _update_command_search(const String &search_text);
	float _score_path(const String &in_search, const String &in_path);
	void _confirmed();
	void _add_command(String in_command_name, String in_key_name, Callable in_binded_action, String in_shortcut_text = "None");
	void _save_history() const;

	EditorCommandPalette();

protected:
	static void register_members();
	void _notification(int in_what);

public:
	void open_popup();
	void get_actions_list(List<String> *in_list_arg) const;
	void add_command(String in_command_name, String in_key_name, Callable in_action_arg, const Ref<Shortcut> &in_shortcut = Ref<Shortcut>());
	void execute_command(const String &in_command_name);
	void register_shortcuts_as_command();
	Ref<Shortcut> add_shortcut_command(const String &in_command, const String &in_key, Ref<Shortcut> in_shortcut);
	void remove_command(String in_key_name);
	static EditorCommandPalette *get_singleton();
};

Ref<Shortcut> ED_SHORTCUT_AND_COMMAND(const String &in_path, const String &in_name_arg, Key in_keycode = Key::NONE, String in_command = "");
Ref<Shortcut> ED_SHORTCUT_ARRAY_AND_COMMAND(const String &in_path, const String &in_name_arg, const PackedInt32Array &in_keycodes, String in_command = "");
