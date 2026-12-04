/**************************************************************************/
/*  editor_help.h                                                         */

#pragma once

#include "core/os/thread.h"
#include "editor/doc/doc_tools.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/stage/timer.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/popup.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/text_edit.h"

class FindBar : public HBoxContainer {
	ORBLIT_CLASS(FindBar, HBoxContainer);

	LineEdit *search_text = nullptr;
	Button *find_prev = nullptr;
	Button *find_next = nullptr;
	Label *matches_label = nullptr;
	Button *hide_button = nullptr;

	RichTextLabel *rich_text_label = nullptr;

	String prev_search;
	int results_count = 0;
	int results_count_to_current = 0;

	virtual void input(const Ref<InputEvent> &in_event) override;

	void _hide_bar();

	void _search_text_changed(const String &in_text);
	void _search_text_submitted(const String &in_text);

	void _update_results_count(bool in_search_previous);
	void _update_matches_label();

protected:
	void _notification(int in_what);

	bool _search(bool in_search_previous = false);

public:
	void set_rich_text_label(RichTextLabel *in_rich_text_label);

	void popup_search();

	bool search_prev();
	bool search_next();

	FindBar();
};

class EditorFileSystemDirectory;

class EditorHelp : public VBoxContainer {
	ORBLIT_CLASS(EditorHelp, VBoxContainer);

	enum MethodType {
		METHOD_TYPE_METHOD,
		METHOD_TYPE_CONSTRUCTOR,
		METHOD_TYPE_OPERATOR,
		METHOD_TYPE_MAX
	};

	bool select_locked = false;
	bool update_pending = false;

	String prev_search;

	String edited_class;

	Vector<Pair<String, int>> section_line;
	HashMap<String, int> method_line;
	HashMap<String, int> signal_line;
	HashMap<String, int> property_line;
	HashMap<String, int> theme_property_line;
	HashMap<String, int> constant_line;
	HashMap<String, int> annotation_line;
	HashMap<String, int> enum_line;
	int description_line = 0;

	RichTextLabel *class_desc = nullptr;
	inline static DocTools *doc = nullptr;
	inline static DocTools *ext_doc = nullptr;

	LineEdit *search = nullptr;
	FindBar *find_bar = nullptr;

	struct ThemeCache {
		Ref<StyleBox> background_style;

		Color text_color;
		Color title_color;
		Color headline_color;
		Color comment_color;
		Color symbol_color;
		Color value_color;
		Color qualifier_color;
		Color type_color;
		Color override_color;
		Color primary_hr_color;
		Color secondary_hr_color;

		Ref<Font> doc_font;
		Ref<Font> doc_bold_font;
		Ref<Font> doc_italic_font;
		Ref<Font> doc_title_font;
		Ref<Font> doc_code_font;
		Ref<Font> doc_kbd_font;

		int doc_font_size = 0;
		int doc_title_font_size = 0;
		int doc_code_font_size = 0;
		int doc_kbd_font_size = 0;
	} theme_cache;

	int scroll_to = -1;
	bool need_save_new_history = false;

	void _help_callback(const String &in_topic);
	void _class_desc_scroll_to_paragraph(int in_line, bool in_save_history);
	bool _need_save_new_history() const;
	void _emit_request_save_new_history(const Dictionary &in_state_arg);

	void _add_text(const String &in_bbcode);
	bool scroll_locked = false;

	//void _button_pressed(int in_idx_arg);
	void _add_type(const String &in_type_arg, const String &in_enum = String(), bool in_is_bitfield = false);
	void _add_type_icon(const String &in_type_arg, int in_size_arg = 0, const String &in_fallback = "");
	void _add_method(const DocData::MethodDoc &in_method, bool in_overview, bool in_override = true);

	void _add_bulletpoint();

	void _push_normal_font();
	void _pop_normal_font();
	void _push_title_font();
	void _pop_title_font();
	void _push_code_font();
	void _pop_code_font();

	void _class_desc_finished();
	void _class_list_select(const String &in_select);
	void _class_desc_select(const String &in_select);
	void _class_desc_resized(bool in_force_update_theme);
	int display_margin = 0;

	Error _goto_desc(const String &in_class, bool in_can_trigger_save_history);
	//void _update_history_buttons();
	void _update_method_list(MethodType in_method_type, const Vector<DocData::MethodDoc> &in_methods);
	void _update_method_descriptions(const DocData::ClassDoc &in_classdoc, MethodType in_method_type, const Vector<DocData::MethodDoc> &in_methods);
	void _update_doc();

	void _request_help(const String &in_string_arg);
	void _search(bool in_search_previous = false);

	inline static int doc_generation_count = 0;
	inline static String doc_version_hash;
	inline static Thread worker_thread;
	inline static Thread loader_thread; // Only load scripts here to avoid deadlocking with main thread.

	inline static SafeFlag _script_docs_loaded = SafeFlag(false);
	inline static LocalVector<DocData::ClassDoc> _docs_to_add;
	inline static LocalVector<String> _docs_to_remove;
	inline static LocalVector<String> _docs_to_remove_by_path;

	static void _wait_for_thread(Thread &in_thread = worker_thread);
	static void _load_doc_thread(void *in_udata);
	static void _gen_doc_thread(void *in_udata);
	static void _gen_extensions_docs();
	static void _process_postponed_docs();
	static void _load_script_doc_cache_thread(void *in_udata);
	static void _regen_script_doc_thread(void *in_udata);
	static void _finish_regen_script_doc_thread(void *in_udata);
	static void _reload_scripts_documentation(EditorFileSystemDirectory *in_dir_arg);
	static void _delete_script_doc_cache();
	static void _compute_doc_version_hash();

	struct PropertyCompare {
		_FORCE_INLINE_ bool operator()(const DocData::PropertyDoc &in_l_arg, const DocData::PropertyDoc &in_r_arg) const {
			// Sort overridden properties above all else.
			if (in_l_arg.overridden == in_r_arg.overridden) {
				return in_l_arg.name.naturalcasecmp_to(in_r_arg.name) < 0;
			}
			return in_l_arg.overridden;
		}
	};

protected:
	virtual void _update_theme_item_cache() override;

	void _notification(int in_what);
	static void register_members();

public:
	static void generate_doc(bool in_use_cache = true, bool in_use_script_cache = true);
	static void cleanup_doc();
	static void load_script_doc_cache();
	static void regenerate_script_doc_cache();
	static void save_script_doc_cache();
	static String get_cache_full_path();
	static String get_script_doc_cache_full_path();

	// Adding scripts to DocData directly may make script doc cache inconsistent. Use methods below when adding script docs.
	// Usage during startup can also cause deadlocks.
	static DocTools *get_doc_data();
	// Method forwarding to underlying DocTools to keep script doc cache consistent.
	static DocData::ClassDoc *get_doc(const String &in_class_name);
	static void add_doc(const DocData::ClassDoc &in_class_doc);
	static void remove_doc(const String &in_class_name);
	static void remove_script_doc_by_path(const String &in_path);
	static bool has_doc(const String &in_class_name);

	static void load_xml_buffer(const uint8_t *in_buffer_arg, int in_size_arg);
	static void remove_class(const String &in_class);

	void go_to_help(const String &in_help);
	void go_to_class(const String &in_class);
	void update_doc();
	void trigger_history_save_on_navigate();
	Dictionary get_state();

	Vector<Pair<String, int>> get_sections();
	void scroll_to_section(int in_section_index);

	void popup_search();
	void search_again(bool in_search_previous = false);

	String get_class();

	void set_focused() { class_desc->grab_focus(); }

	int get_scroll() const;
	void set_scroll(int in_scroll);

	static void init_gdext_pointers();

	EditorHelp();
};

class EditorHelpBit : public VBoxContainer {
	ORBLIT_CLASS(EditorHelpBit, VBoxContainer);

	enum SymbolHint {
		SYMBOL_HINT_NONE,
		SYMBOL_HINT_INHERITANCE, // [ < ParentClass[ < ...]]
		SYMBOL_HINT_ASSIGNABLE, // [: Type][ = value]
		SYMBOL_HINT_SIGNATURE, // (arguments)[ -> Type][ qualifiers]
	};

	struct DocType {
		String type;
		String enumeration;
		bool is_bitfield = false;
	};

	struct ArgumentData {
		String name;
		DocType doc_type;
		String default_value;
	};

	struct HelpData {
		String description;
		String experimental_message;
		DocType doc_type;
		String value;
		Vector<ArgumentData> arguments;
		ArgumentData rest_argument;
		String qualifiers;
		String resource_path;
	};

	inline static HashMap<StringName, HelpData> doc_class_cache;
	inline static HashMap<StringName, HashMap<StringName, HelpData>> doc_enum_cache;
	inline static HashMap<StringName, HashMap<StringName, HelpData>> doc_constant_cache;
	inline static HashMap<StringName, HashMap<StringName, HelpData>> doc_property_cache;
	inline static HashMap<StringName, HashMap<StringName, HelpData>> doc_theme_item_cache;
	inline static HashMap<StringName, HashMap<StringName, HelpData>> doc_method_cache;
	inline static HashMap<StringName, HashMap<StringName, HelpData>> doc_signal_cache;
	inline static HashMap<StringName, HashMap<StringName, HelpData>> doc_annotation_cache;

	RichTextLabel *title = nullptr;
	RichTextLabel *content = nullptr;

	bool use_class_prefix = false;

	String current_symbol;
	String current_prologue;

	String symbol_doc_link;
	String symbol_class_name;
	String symbol_type;
	String symbol_name;
	SymbolHint symbol_hint = SYMBOL_HINT_NONE;

	HelpData help_data;

	float content_min_height = 0.0;
	float content_max_height = 0.0;

	static HelpData _get_class_help_data(const StringName &in_class_name);
	static HelpData _get_enum_help_data(const StringName &in_class_name, const StringName &in_enum_name);
	static HelpData _get_constant_help_data(const StringName &in_class_name, const StringName &in_constant_name);
	static HelpData _get_property_help_data(const StringName &in_class_name, const StringName &in_property_name);
	static HelpData _get_theme_item_help_data(const StringName &in_class_name, const StringName &in_theme_item_name);
	static HelpData _get_method_help_data(const StringName &in_class_name, const StringName &in_method_name);
	static HelpData _get_signal_help_data(const StringName &in_class_name, const StringName &in_signal_name);
	static HelpData _get_annotation_help_data(const StringName &in_class_name, const StringName &in_annotation_name);

	void _add_type_to_title(const DocType &in_doc_type);
	void _update_labels();
	void _go_to_help(const String &in_what);
	void _go_to_url(const String &in_what);
	void _meta_clicked(const String &in_select);

protected:
	static void register_members();
	void _notification(int in_what);

public:
	static void clear_cache();
	static String get_as_plain_text(const String &in_symbol, const String &in_prologue = String());

	void parse_symbol(const String &in_symbol, const String &in_prologue = String());
	void set_custom_text(const String &in_type_arg, const String &in_name_arg, const String &in_description);

	void set_content_height_limits(float in_min, float in_max);
	void update_content_height();

	void override_custom_minimum_width(float in_min_width);

	EditorHelpBit(
			const String &in_symbol = String(),
			const String &in_prologue = String(),
			bool in_use_class_prefix = false,
			bool in_allow_selection = true,
			bool in_in_tooltip = false);
};

// Standard tooltips do not allow you to hover over them.
// This class is intended as a temporary workaround.
class EditorHelpBitTooltip : public PopupPanel {
	ORBLIT_CLASS(EditorHelpBitTooltip, PopupPanel);

	static bool _is_tooltip_visible;

	RichTextLabel *diagnostics_label;
	VBoxContainer *vbox;

	Timer *timer = nullptr;
	uint64_t _enter_tree_time = 0;
	bool _is_mouse_inside_tooltip = false;
	bool _is_shortcut_pressed = false;

	static Control *_make_invisible_control();

	void _start_timer();
	void _target_gui_input(const Ref<InputEvent> &in_event);
	void _shortcut_pressed(Control *in_target);

protected:
	void _notification(int in_what);

public:
	// The returned control is an orphan node, which is to make the standard tooltip invisible.
	[[nodiscard]] static Control *make_tooltip(
			Control *in_target,
			const String &in_symbol,
			const String &in_prologue = String(),
			bool in_use_class_prefix = false,
			bool in_shortcut = false,
			const String &in_diagnostics = String());

	void popup_under_position(const Point2 &in_point);

	bool is_shortcut_pressed() const { return _is_shortcut_pressed; }

	EditorHelpBitTooltip(Control *in_target, bool in_shortcut = false);
};

class EditorSyntaxHighlighter;

class EditorHelpHighlighter {
public:
	enum Language {
		LANGUAGE_CSHARP,
		LANGUAGE_MAX,
	};

private:
	using HighlightData = Vector<Pair<int, Color>>;

	static EditorHelpHighlighter *singleton;

	HashMap<String, HighlightData> highlight_data_caches[LANGUAGE_MAX];

	TextEdit *text_edits[LANGUAGE_MAX];
	Ref<Script> scripts[LANGUAGE_MAX];
	Ref<EditorSyntaxHighlighter> highlighters[LANGUAGE_MAX];

	HighlightData _get_highlight_data(Language in_language, const String &in_source, bool in_use_cache);

public:
	static void create_singleton();
	static void free_singleton();
	static EditorHelpHighlighter *get_singleton();

	void highlight(RichTextLabel *in_rich_text_label, Language in_language, const String &in_source, bool in_use_cache);
	void clear_cache();

	EditorHelpHighlighter();
	virtual ~EditorHelpHighlighter();
};
