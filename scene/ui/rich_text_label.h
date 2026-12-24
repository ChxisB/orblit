/**************************************************************************/
/*  rich_text_label.h                                                     */

#pragma once

#include "core/containers/rid_owner.h"
#include "core/object/worker_thread_pool.h"
#include "scene/resources/text_paragraph.h"
#include "scene/ui/control.h"

#ifdef TOOLS_ENABLED
#include "editor/themes/editor_scale.h"
#endif

class CharFXTransform;
class Label;
class PopupMenu;
class RichTextEffect;
class Texture2D;
class Timer;
class VScrollBar;

/* Shows text that carries its own styling. The text is a tree of tags, built
 * with push calls or parsed from BBCode, and shaped one paragraph at a time,
 * on a worker thread when `threaded` is set. */
class RichTextLabel : public Control {
	ORBLIT_CLASS(RichTextLabel, Control);

	// A line is painted once per step, so that no glyph covers the outline or shadow of its neighbor.
	enum RTLDrawStep {
		DRAW_STEP_BACKGROUND,
		DRAW_STEP_SHADOW_OUTLINE,
		DRAW_STEP_SHADOW,
		DRAW_STEP_OUTLINE,
		DRAW_STEP_TEXT,
		DRAW_STEP_FOREGROUND,
		DRAW_STEP_MAX,
	};

public:
	// The values of the bound enums are part of the script API.
	enum ListType { LIST_NUMBERS,
		LIST_LETTERS,
		LIST_ROMAN,
		LIST_DOTS };

	enum MetaUnderline { META_UNDERLINE_NEVER,
		META_UNDERLINE_ALWAYS,
		META_UNDERLINE_ON_HOVER };

	enum ItemType {
		// Content, the only items that take characters.
		ITEM_FRAME,
		ITEM_TEXT,
		ITEM_IMAGE,
		ITEM_NEWLINE,
		// Glyph style.
		ITEM_FONT,
		ITEM_FONT_SIZE,
		ITEM_FONT_FEATURES,
		ITEM_COLOR,
		ITEM_OUTLINE_SIZE,
		ITEM_OUTLINE_COLOR,
		// Strokes through or under a span.
		ITEM_UNDERLINE,
		ITEM_STRIKETHROUGH,
		// Block layout.
		ITEM_PARAGRAPH,
		ITEM_INDENT,
		ITEM_LIST,
		ITEM_TABLE,
		// Built-in animations.
		ITEM_FADE,
		ITEM_SHAKE,
		ITEM_WAVE,
		ITEM_TORNADO,
		ITEM_RAINBOW,
		ITEM_PULSE,
		// Highlights behind and over a span.
		ITEM_BGCOLOR,
		ITEM_FGCOLOR,
		// Everything else.
		ITEM_META,
		ITEM_HINT,
		ITEM_DROPCAP,
		ITEM_CUSTOMFX,
		ITEM_CONTEXT,
		ITEM_LANGUAGE,
	};

	enum MenuItems { MENU_COPY,
		MENU_SELECT_ALL,
		MENU_MAX };

	// The theme font a font tag stands for. RTL_CUSTOM_FONT brings its own.
	enum DefaultFont { RTL_NORMAL_FONT,
		RTL_BOLD_FONT,
		RTL_ITALICS_FONT,
		RTL_BOLD_ITALICS_FONT,
		RTL_MONO_FONT,
		RTL_CUSTOM_FONT };

	// Which fields of an image `update_image` is asked to replace.
	enum ImageUpdateMask {
		UPDATE_TEXTURE = 1 << 0,
		UPDATE_SIZE = 1 << 1,
		UPDATE_COLOR = 1 << 2,
		UPDATE_ALIGNMENT = 1 << 3,
		UPDATE_REGION = 1 << 4,
		UPDATE_PAD = 1 << 5,
		UPDATE_TOOLTIP = 1 << 6,
		UPDATE_WIDTH_UNIT = 1 << 7,
	};

	// What an image width or height counts. EM follows the font size at the image.
	enum ImageUnit { IMAGE_UNIT_PIXEL,
		IMAGE_UNIT_PERCENT,
		IMAGE_UNIT_EM };

	// Where the paths written in BBCode may point. Text from an untrusted source should keep this narrow.
	enum ResourceAccessFlag {
		RESOURCE_ACCESS_RESOURCES = 1 << 0,
		RESOURCE_ACCESS_USERDATA = 1 << 1,
		RESOURCE_ACCESS_FILESYSTEM = 1 << 2,
		RESOURCE_ACCESS_PIPE = 1 << 3,
		RESOURCE_ACCESS_NETWORK = 1 << 4,
	};

protected:
	virtual void _update_theme_item_cache() override;

	void _notification(int in_what);
	static void register_members();

private:
	struct Item;
	struct BBCodeParser;

	/* One shaped paragraph of a frame. */
	struct Line {
		// The item the paragraph starts after. It is the main frame for the first paragraph of the document.
		Item *from = nullptr;

		Ref<TextParagraph> text_buf;
		// A copy cut to the visible characters, kept so that `text_buf` stays whole.
		Ref<TextParagraph> text_buf_disp;
		Vector2 offset;
		float indent = 0.0;
		int char_offset = 0;
		int char_count = 0;
		bool last_line = false;

		// The bullet or number of a list row, shaped apart so that it hangs outside the indent.
		Ref<TextLine> text_prefix;
		float prefix_width = 0;
		Color prefix_color = Color(0, 0, 0, 0);
		Color prefix_outline_color = Color(0, 0, 0, 0);
		int prefix_outline_size = -1;

		// The style in force at the first character, which the drop cap is painted with.
		Item *dc_item = nullptr;
		Color dc_color;
		Color dc_ol_color;
		int dc_ol_size = 0;

		RID accessibility_line_element;
		RID accessibility_text_element;

		Line() { text_buf.instantiate(); }
		~Line();
		void free_accessibility_elements();

		_FORCE_INLINE_ float get_height(float in_line_separation, float in_paragraph_separation) const {
			return offset.y + text_buf->get_size().y + text_buf->get_line_count() * in_line_separation + in_paragraph_separation;
		}
	};

	/* One node of the document. An item is content or a tag, and a tag owns
	 * what was added while it was open. */
	struct Item {
		ItemType type = ITEM_FRAME;
		// The tag that was open when the item was added. It bounds a span of the text and says nothing about layout.
		Item *parent = nullptr;
		List<Item *> subitems;
		// Where the item sits in `parent->subitems`, so that removing it needs no search.
		List<Item *>::Element *E = nullptr;
		// The paragraph of the enclosing frame that holds the item.
		int line = 0;
		// Creation order, and the characters that precede the item in its frame.
		int index = 0;
		int char_ofs = 0;
		// Set on items that signals refer back to, so that a stale signal finds nothing.
		RID rid;
		RID accessibility_item_element;

		// Only the main frame and a paragraph are cleared this way.
		void _clear_children() {
			while (subitems.size()) {
				heap_delete(subitems.front()->get());
				subitems.pop_front();
			}
		}

		virtual ~Item() {
			_clear_children();
			if (rid.is_valid()) {
				items.free(rid);
			}
		}
	};

	// Stamps the type on an item when it is made, which keeps the two from drifting apart.
	template <ItemType TYPE, typename Base = Item>
	struct Tagged : public Base {
		Tagged() { this->type = TYPE; }
	};

	/* A frame holds paragraphs of its own: the whole document, or one table cell. */
	struct ItemFrame : public Tagged<ITEM_FRAME> {
		LocalVector<Line> lines;
		ItemFrame *parent_frame = nullptr;
		bool cell = false;

		// The first paragraph each pass still has to redo. Atomic because the shaping thread advances them.
		std::atomic<int> first_invalid_line{ 0 };
		std::atomic<int> first_invalid_font_line{ 0 };
		std::atomic<int> first_resized_line{ 0 };

		// Cell decoration and size limits. A negative size is not set.
		Rect2 padding;
		Color odd_row_bg = Color(0, 0, 0, 0);
		Color even_row_bg = Color(0, 0, 0, 0);
		Color border = Color(0, 0, 0, 0);
		Size2 min_size_over = Size2(-1, -1);
		Size2 max_size_over = Size2(-1, -1);
	};

	struct ItemText : public Tagged<ITEM_TEXT> {
		String text;
	};

	/* A large first letter that the paragraph wraps around. */
	struct ItemDropcap : public Tagged<ITEM_DROPCAP> {
		String text;
		Ref<Font> font;
		int font_size = 0;
		int ol_size = 0;
		Color color;
		Color ol_color;
		Rect2 dropcap_margins;
		ObjectID owner;
		~ItemDropcap();
	};

	struct ItemImage : public Tagged<ITEM_IMAGE> {
		Ref<Texture2D> image;
		Rect2 region;
		// What the caller asked for, then what that came to for this image.
		Size2 rq_size;
		Size2 size;
		ImageUnit width_unit = IMAGE_UNIT_PIXEL;
		ImageUnit height_unit = IMAGE_UNIT_PIXEL;
		InlineAlignment inline_align = INLINE_ALIGNMENT_CENTER;
		Color color;
		// Room left around the image, filled by a smaller texture.
		bool pad = false;
		// The handle `update_image` finds the image by.
		Variant key;
		String tooltip;
		String alt_text;
		ObjectID owner;
		~ItemImage();
	};

	struct ItemFont : public Tagged<ITEM_FONT> {
		DefaultFont def_font = RTL_CUSTOM_FONT;
		Ref<Font> font;
		int font_size = 0;
		// Set when the tag changes only part of the theme font, and so follows it on a theme change.
		bool variation = false;
		bool def_size = false;
		ObjectID owner;
		~ItemFont();
	};

	struct ItemFontSize : public Tagged<ITEM_FONT_SIZE> {
		int font_size = 16;
	};

	struct ItemOutlineSize : public Tagged<ITEM_OUTLINE_SIZE> {
		int outline_size = 0;
	};

	// The tags that carry one color and nothing else.
	template <ItemType TYPE>
	struct ColorTag : public Tagged<TYPE> {
		Color color;
	};
	using ItemColor = ColorTag<ITEM_COLOR>;
	using ItemOutlineColor = ColorTag<ITEM_OUTLINE_COLOR>;
	using ItemUnderline = ColorTag<ITEM_UNDERLINE>;
	using ItemStrikethrough = ColorTag<ITEM_STRIKETHROUGH>;
	using ItemBGColor = ColorTag<ITEM_BGCOLOR>;
	using ItemFGColor = ColorTag<ITEM_FGCOLOR>;

	/* A span that reports clicks and hovering with a value of the caller's. */
	struct ItemMeta : public Tagged<ITEM_META> {
		Variant meta;
		String tooltip;
		MetaUnderline underline = META_UNDERLINE_ALWAYS;
	};

	struct ItemHint : public Tagged<ITEM_HINT> {
		String description;
	};

	struct ItemLanguage : public Tagged<ITEM_LANGUAGE> {
		String language;
	};

	struct ItemParagraph : public Tagged<ITEM_PARAGRAPH> {
		HorizontalAlignment alignment = HORIZONTAL_ALIGNMENT_LEFT;
		Control::TextDirection direction = Control::TEXT_DIRECTION_AUTO;
		String language;
		TextSystem::StructuredTextParser st_parser = TextSystem::STRUCTURED_TEXT_DEFAULT;
		BitField<TextSystem::JustificationFlag> jst_flags = TextSystem::JUSTIFICATION_WORD_BOUND | TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_SKIP_LAST_LINE | TextSystem::JUSTIFICATION_DO_NOT_SKIP_SINGLE_LINE;
		PackedFloat32Array tab_stops;
	};

	struct ItemIndent : public Tagged<ITEM_INDENT> {
		int level = 0;
	};

	struct ItemList : public Tagged<ITEM_LIST> {
		ListType list_type = LIST_DOTS;
		int level = 0;
		bool capitalize = false;
		String bullet = U"•";
		// The widest prefix seen, which every row of the list is indented by.
		float max_width = 0;
	};

	struct ItemNewline : public Tagged<ITEM_NEWLINE> {};

	struct ItemTable : public Tagged<ITEM_TABLE> {
		struct Column {
			String name;
			// A column that expands takes spare width in proportion to its ratio.
			int expand_ratio = 0;
			bool expand = false;
			bool shrink = true;
			// The narrowest and widest its content can be, and the width it got.
			int min_width = 0;
			int max_width = 0;
			int width = 0;
		};

		String name;
		LocalVector<Column> columns;
		LocalVector<float> rows;
		LocalVector<float> rows_baseline;
		InlineAlignment inline_align = INLINE_ALIGNMENT_TOP;
		// Which row lines up with the surrounding text. Negative means the whole table.
		int align_to_row = -1;
		int total_width = 0;
		int total_height = 0;
		int char_count = 0;
	};

	struct ItemContext : public Tagged<ITEM_CONTEXT> {};

	struct ItemFade : public Tagged<ITEM_FADE> {
		int starting_index = 0;
		int length = 0;
	};

	/* The state every animated tag keeps between frames. */
	struct ItemFX : public Item {
		double elapsed_time = 0.f;
		// Set when cursive glyphs move as one piece.
		bool connected = true;
	};

	struct ItemShake : public Tagged<ITEM_SHAKE, ItemFX> {
		int strength = 0;
		float rate = 0.0f;
		// Two draws, so that a glyph can be eased from the old place to the new one.
		uint64_t _current_rng = 0;
		uint64_t _previous_rng = 0;
		Vector2 prev_off;

		void reroll_random() {
			_previous_rng = _current_rng;
			_current_rng = Math::rand();
		}

		// Each glyph reads the same draw rotated by its index, which spares a draw per glyph.
		static uint64_t _rotate(uint64_t in_bits, int in_by) {
			const int by = in_by & 63;
			return (in_bits >> by) | (in_bits << ((64 - by) & 63));
		}
		uint64_t offset_random(int in_index) const { return _rotate(_current_rng, in_index); }
		uint64_t offset_previous_random(int in_index) const { return _rotate(_previous_rng, in_index); }
	};

	struct ItemWave : public Tagged<ITEM_WAVE, ItemFX> {
		float frequency = 1.0f;
		float amplitude = 1.0f;
		Vector2 prev_off;
	};

	struct ItemTornado : public Tagged<ITEM_TORNADO, ItemFX> {
		float frequency = 1.0f;
		float radius = 1.0f;
		Vector2 prev_off;
	};

	struct ItemRainbow : public Tagged<ITEM_RAINBOW, ItemFX> {
		float frequency = 1.0f;
		float speed = 1.0f;
		float saturation = 0.9f;
		float value = 1.0f;
	};

	struct ItemPulse : public Tagged<ITEM_PULSE, ItemFX> {
		float frequency = 1.0f;
		float ease = -2.0f;
		Color color = Color(1.0, 1.0, 1.0, 0.25);
	};

	struct ItemCustomFX : public Tagged<ITEM_CUSTOMFX, ItemFX> {
		Ref<RichTextEffect> custom_effect;
		Ref<CharFXTransform> char_fx_transform;

		ItemCustomFX();
		virtual ~ItemCustomFX();
	};

	// Whether the tag changes how glyphs look, so that a list prefix has to repeat it.
	static bool _is_formatting_item(ItemType in_type) {
		switch (in_type) {
			case ITEM_FRAME:
			case ITEM_TEXT:
			case ITEM_IMAGE:
			case ITEM_NEWLINE:
			case ITEM_PARAGRAPH:
			case ITEM_INDENT:
			case ITEM_LIST:
			case ITEM_TABLE:
			case ITEM_DROPCAP:
			case ITEM_CONTEXT:
				return false;
			default:
				return true;
		}
	}

	/* The document. `current` is the tag that new items go into, and
	 * `current_frame` the frame that new paragraphs go into. */
	ItemFrame *main = nullptr;
	Item *current = nullptr;
	ItemFrame *current_frame = nullptr;
	List<String> tag_stack;
	HashSet<RID> hr_list;
	static inline RID_PtrOwner<Item, true> items{ 65536, 1048576 };

	/* Source. `text` is what was set, and stops describing the document once
	 * push calls change it. */
	String text;
	bool use_bbcode = false;
	bool internal_stack_editing = false;
	bool stack_externally_modified = false;
	BitField<ResourceAccessFlag> access_flags = RESOURCE_ACCESS_RESOURCES | RESOURCE_ACCESS_USERDATA;
	Array custom_effects;

	/* Shaping. `data_mutex` guards the document while the worker reads it. */
	Mutex data_mutex;
	WorkerThreadPool::TaskID task = WorkerThreadPool::INVALID_TASK_ID;
	bool threaded = false;
	std::atomic<bool> stop_thread;
	std::atomic<bool> updating;
	std::atomic<bool> validating;
	std::atomic<bool> parsing_bbcode;
	std::atomic<double> loaded;
	// When the worker started, and how long it may run before a progress bar is worth showing.
	uint64_t loading_started = 0;
	int progress_delay = 1000;

	/* Layout defaults, which tags override. */
	TextSystem::AutowrapMode autowrap_mode = TextSystem::AUTOWRAP_WORD_SMART;
	BitField<TextSystem::LineBreakFlag> autowrap_flags_trim = TextSystem::BREAK_TRIM_START_EDGE_SPACES | TextSystem::BREAK_TRIM_END_EDGE_SPACES;
	HorizontalAlignment default_alignment = HORIZONTAL_ALIGNMENT_LEFT;
	VerticalAlignment vertical_alignment = VERTICAL_ALIGNMENT_TOP;
	BitField<TextSystem::JustificationFlag> default_jst_flags = TextSystem::JUSTIFICATION_WORD_BOUND | TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_SKIP_LAST_LINE | TextSystem::JUSTIFICATION_DO_NOT_SKIP_SINGLE_LINE;
	PackedFloat32Array default_tab_stops;
	int tab_size = 4;
	String language;
	TextDirection text_direction = TEXT_DIRECTION_AUTO;
	TextSystem::StructuredTextParser st_parser = TextSystem::STRUCTURED_TEXT_DEFAULT;
	Array st_args;
	bool underline_meta = true;
	bool underline_hint = true;
	bool use_selected_font_color = false;

	/* Sizing to the content or to the control. */
	bool fit_content = false;
	bool resize_font_to_fit = false;
	int minimum_font_size = 10;
	int maximum_font_size = 60;
	mutable int current_fitted_font_size = -1;

	/* Partial reveal, for typewriter effects. */
	int visible_characters = -1;
	float visible_ratio = 1.0;
	TextSystem::VisibleCharactersBehavior visible_chars_behavior = TextSystem::VC_CHARS_BEFORE_SHAPING;

	/* Scrolling. */
	VScrollBar *vscroll = nullptr;
	int scroll_w = 0;
	bool scroll_visible = false;
	bool scroll_active = true;
	bool scroll_updated = false;
	bool updating_scroll = false;
	// `scroll_follow` is the setting. `scroll_following` is off while the user has scrolled away from the end.
	bool scroll_follow = false;
	bool scroll_following = false;
	bool scroll_follow_visible_characters = false;
	int follow_vc_pos = 0;

	/* What the last draw put on screen. */
	Rect2i visible_rect;
	int first_line = 0;
	int character_inside_first_drawn_subline = 0;
	int current_idx = 1;
	int current_char_ofs = 0;
	int visible_paragraph_count = 0;
	int visible_line_count = 0;

	/* Selection, as three places in the document: where the drag began and the
	 * two ends in reading order. */
	struct Selection {
		enum SelectionMode {
			SINGLE_CLICK,
			DOUBLE_CLICK,
			TRIPLE_CLICK,
		};

		ItemFrame *click_frame = nullptr;
		Item *click_item = nullptr;
		int click_line = 0;
		int click_char = 0;

		ItemFrame *from_frame = nullptr;
		Item *from_item = nullptr;
		int from_line = 0;
		int from_char = 0;

		ItemFrame *to_frame = nullptr;
		Item *to_item = nullptr;
		int to_line = 0;
		int to_char = 0;

		SelectionMode selection_mode = SINGLE_CLICK;
		bool enabled = false;
		// The two ends mean something only while this is set.
		bool active = false;
		bool drag_attempt = false;
	};

	Selection selection;
	Callable selection_modifier;
	bool deselect_on_focus_loss_enabled = true;
	bool drag_and_drop_selection_enabled = true;
	uint64_t last_double_click = 0;
	Vector2 last_double_click_pos;

	/* Pointer and keyboard. */
	ItemMeta *meta_hovering = nullptr;
	Variant current_meta;
	ItemFrame *keyboard_focus_frame = nullptr;
	Item *keyboard_focus_item = nullptr;
	int keyboard_focus_line = 0;
	bool keyboard_focus_on_text = true;
	bool shortcut_keys_enabled = true;
	bool context_menu_enabled = false;
	PopupMenu *menu = nullptr;

	RID accessibility_scroll_element;
	// Bounds in the control, keyed by element, so that actions can scroll to one.
	HashMap<RID, Rect2> ac_element_bounds_cache;

	/* The shaping pass and the worker that may run it. */
	void _thread_function(void *in_userdata);
	void _thread_end();
	void _stop_thread();
	bool _validate_line_caches();
	void _process_line_caches();
	bool _start_shaping_thread();
	bool _shape_lines_now();
	void _finish_validation();

	/* What the passes that bring the paragraphs up to date measure once. */
	struct LayoutPass {
		Rect2 text_rect;
		int wrap_width = 0;
		float control_height = 0;
		float old_scroll = 0;
	};

	LayoutPass _begin_layout_pass() const;
	void _update_invalid_fonts();
	void _resize_invalid_lines(const LayoutPass &in_pass);
	void _refresh_shaped_lines();
	bool _shape_invalid_lines(const LayoutPass &in_pass);
	bool _refresh_lines_before(int in_first_invalid, const LayoutPass &in_pass);
	bool _shape_lines_from(int in_first_invalid, int in_char_offset, const LayoutPass &in_pass);
	float _update_scroll_exceeds(float in_total_height, const LayoutPass &in_pass, int in_line_index);
	bool _needs_font_fit() const;
	void _fit_font_to_height(const Rect2 &in_text_rect);

	/* Bringing the document up to date after a property changed. */
	void _reparse_or_reshape();
	void _reshape_all();
	void _refit_fonts();
	void _invalidate_accessibility();
	void _invalidate_current_line(ItemFrame *in_frame_arg);
	void _invalidate_from_paragraph(int in_paragraph);
	void _texture_changed(RID in_item);

	void _update_follow_vc();
	void _prepare_scroll_anchor();
	void _restore_scroll_to_first_drawn_line();
	bool _validate_resource_path(const String &in_path) const;

	/* Building and pruning the document. */
	struct RemovalShift;
	static int _get_own_character_count(const Item &in_item);
	void _add_item(Item *in_item, bool in_enter = false, bool in_ensure_newline = false);
	void _attach_item(Item *in_item);
	void _break_line_before(Item *in_item);
	void _append_text_segment(const String &in_segment);
	void _append_line_break();
	void _leave_current_tag();
	void _pop_tag_stack();
	void _reset_item_tree();
	void _erase_paragraph(int in_paragraph);
	void _delete_items(const HashSet<Item *> &in_erase_list);
	void _reparent_past_erased(Item *in_item, const HashSet<Item *> &in_erase_list);
	void _remove_frame(HashSet<Item *> &out_erase_list, ItemFrame *in_frame_arg, int in_line, const RemovalShift &in_shift);
	void _remove_table_cells(HashSet<Item *> &out_erase_list, ItemTable *in_table, const RemovalShift &in_shift);
	void _shift_lines_after_removal(int in_paragraph);
	bool _has_effect_items() const;

	/* Context menu. */
	void _generate_context_menu();
	void _update_context_menu();
	void _update_context_menu_item(MenuItems in_item, const StringName &in_action);

	static int _get_char_position(const ItemFrame *in_frame, int in_line, int in_char);
	bool _is_click_inside_selection() const;
	Label *_make_drag_preview(const String &in_dragged) const;

	/* Progress of a walk that collects the selected text. */
	struct SelectionScan {
		bool from_found = false;
		bool to_found = false;
	};

	/* What a search looks for. */
	struct SearchQuery {
		const String &needle;
		bool backwards;

		// A backward search starts at the end of a line, a forward search at its start.
		int first_char() const { return backwards ? -1 : 0; }
	};

	/* The lines of the main frame that a search walks when the selected line
	 * and its table have no hit. */
	struct SearchSweep {
		int line_count;
		int first_line;
		int stop_line;
	};

	static String _get_item_text(const Item *in_item);
	String _get_line_text(ItemFrame *in_frame, int in_line, SelectionScan &io_scan) const;
	String _get_table_text(ItemTable *in_table, SelectionScan &io_scan) const;
	bool _search_line(ItemFrame *in_frame, int in_line, const SearchQuery &in_query, int in_start_char);
	bool _search_cell(List<Item *>::Element *in_cell, const SearchQuery &in_query, int in_from_line);
	bool _search_cells_from(List<Item *>::Element *in_first_cell, const SearchQuery &in_query);
	bool _search_rest_of_table(const SearchQuery &in_query);
	bool _search_near_selection(const SearchQuery &in_query, SearchSweep &out_sweep);
	bool _search_lines(const SearchQuery &in_query, const SearchSweep &in_sweep);

	float _get_subline_pitch(const Ref<TextParagraph> &in_text, int in_subline) const;
	int _find_paragraph_of_line(int in_line, int &out_first_line) const;
	bool _find_line_top(int in_line, float &out_top) const;
	int _find_paragraph_with_char(int in_char) const;
	static int _get_item_char_count(const Item *in_item);
	int _get_capped_natural_width(float in_style_width) const;

	int _find_line_with_char(int in_char, int in_line_count) const;
	void _stack_lines(int in_first, int in_end, float &io_top);
	void _reflow_for_visible_characters(int in_previous_visible);

	void _create_main_frame();
	void _create_scroll_bar();
	void _create_selection_timer();

	/* A font and its size. */
	struct SpanFont {
		Ref<Font> font;
		int size = 0;
	};

	/* The lists around an item, innermost first, and the row of each list that holds the item. */
	struct ListNesting {
		Vector<int> index;
		Vector<ItemList *> items;
	};

	struct ListRun {
		ItemFrame *frame = nullptr;
		int first_line = 0;
		int base_font_size = 0;
	};

	/* One paragraph of a frame, the width it may use and the height at which it starts. */
	struct LineBox {
		ItemFrame *frame = nullptr;
		int line = 0;
		int width = 0;
		float top = 0;
	};

	/* The height a table cell takes and the baseline of its tallest line. */
	struct CellExtent {
		float height = 0;
		float baseline = 0;
	};

	struct LineShaper;
	struct ColumnPool;

	float _shape_line(const LineBox &in_box, const SpanFont &in_base, int &io_char_offset);
	float _resize_line(const LineBox &in_box, const SpanFont &in_base);
	BitField<TextSystem::LineBreakFlag> _get_line_break_flags() const;
	static Item *_get_next_line_start(const ItemFrame *in_frame, int in_line);
	void _align_tabs(const Ref<TextParagraph> &io_text, const PackedFloat32Array &in_tab_stops, const SpanFont &in_base) const;
	void _align_shown_tabs(const Ref<TextParagraph> &io_text, const PackedFloat32Array &in_tab_stops, const SpanFont &in_base) const;
	static bool _is_relatively_sized(const ItemImage &in_image);
	Size2 _get_inline_image_size(ItemImage *in_image, int in_line_width, int in_base_font_size);
	void _resize_inline_object(Line &io_line, const RID &in_key, const Size2 &in_size, InlineAlignment in_align, float in_baseline);
	float _get_table_baseline(const ItemTable &in_table) const;
	void _resize_table_object(Line &io_line, ItemTable *in_table);
	CellExtent _layout_table_cell(ItemFrame *in_cell, int in_column_width, const Vector2 &in_offset);
	void _resize_table_cells(ItemTable *in_table, const SpanFont &in_base);
	int _get_table_max_width(const ItemTable &in_table) const;
	SpanFont _normal_font(int in_size) const { return { theme_cache.normal_font, in_size }; }
	int _get_layout_font_size() const { return current_fitted_font_size > 0 ? current_fitted_font_size : theme_cache.normal_font_size; }

	int _get_line_max_width(ItemFrame *in_frame_arg, int in_line) const;
	void _update_table_column_width(ItemTable *in_table_arg, int in_available_width);
	void _update_table_size(ItemTable *in_table_arg);

	void _update_line_font(ItemFrame *in_frame_arg, int in_line, const Ref<Font> &in_base_font, int in_base_font_size);
	struct DrawStyle {
		Color base_color;
		int outline_size = 0;
		Color outline_color;
		Color shadow_color;
		int shadow_outline_size = 0;
		Point2 shadow_offset;
	};

	struct LinePlacement {
		ItemFrame *frame = nullptr;
		int line = 0;
		Vector2 offset;
		int width = 0;
		float vsep = 0;
	};

	struct LineDrawer;
	int _draw_line(const LinePlacement &in_place, const DrawStyle &in_style, int &io_processed_glyphs);

	/* What a click or a hover found. The frame is the table cell or the main text that holds the line. */
	struct ClickResult {
		ItemFrame *frame = nullptr;
		int line = 0;
		Item *item = nullptr;
		int character = 0;
		bool outside = true;
	};

	struct ClickQuery {
		Point2i point;
		bool meta = false;
		float extra_line_height = 0;
	};

	struct VerticalLayout {
		float begin = 0;
		float separation = 0;
	};

	enum class ScrollStep {
		PAGE_UP,
		PAGE_DOWN,
		LINE_UP,
		LINE_DOWN,
		TOP,
		BOTTOM,
	};

	struct ClickFinder;
	void _find_click(const Point2i &in_click, bool in_meta, ClickResult &out_result);
	void _find_click_in_line(const LinePlacement &in_place, const ClickQuery &in_query, ClickResult &io_result);
	Item *_find_item_under(const Point2i &in_point) const;
	VerticalLayout _get_vertical_layout(const Rect2 &in_text_rect, int in_from_line, int in_to_line) const;
	float _get_line_origin_x(const ItemFrame *in_frame, const Line &in_line, int in_frame_width, float in_text_width) const;
	static float _align_line_x(float in_x, const TextParagraph &in_text, bool in_rtl, float in_width, float in_length);
	static float _shift_for_dropcap(float in_x, const TextParagraph &in_text, int in_subline, bool in_rtl);
	void _accessibility_update_line(const RID &in_parent, const LinePlacement &in_place);

	void _handle_mouse_button(const Ref<InputEventMouseButton> &in_button);
	bool _scroll_with_wheel(const Ref<InputEventMouseButton> &in_button);
	void _handle_left_press(const Ref<InputEventMouseButton> &in_button);
	void _handle_left_release(const Ref<InputEventMouseButton> &in_button);
	void _select_word_at_double_click(const Ref<InputEventMouseButton> &in_button);
	void _select_paragraph(const ClickResult &in_click);
	void _start_selection_at(const ClickResult &in_click);
	void _begin_drag_selecting();
	void _publish_selection_to_primary_clipboard();
	void _set_selection_span(const ClickResult &in_where, int in_from_char, int in_to_char);
	void _clear_selection_ends();
	void _remember_click(const ClickResult &in_click);
	void _popup_context_menu(const Point2 &in_screen_position);
	void _handle_key(const Ref<InputEventKey> &in_key);
	bool _scroll_with_key(const Ref<InputEventKey> &in_key);
	void _scroll_by_step(ScrollStep in_step);
	bool _move_keyboard_focus(const Ref<InputEventKey> &in_key);
	bool _handle_shortcut_key(const Ref<InputEventKey> &in_key);
	void _set_keyboard_focus(ItemFrame *in_frame, Item *in_item, bool in_on_text);
	bool _try_focus_object(ItemFrame *in_frame, Item *in_item);
	bool _try_focus_line_start(ItemFrame *in_frame, Item *in_item);
	void _focus_previous_item();
	void _focus_next_item();
	void _update_meta_hover();
	void _scroll_while_dragging();
	Vector2i _find_word_around(ItemFrame *in_frame, int in_line, int in_position);
	void _expand_selection_to_mode();

	String _roman(int in_num, bool in_capitalize) const;
	String _letters(int in_num, bool in_capitalize) const;

	/* The nearest tag of one kind that encloses an item. Tags nest through `parent`. */
	template <typename TagType>
	static TagType *_nearest_tag(Item *in_item, ItemType in_type) {
		for (Item *item = in_item; item != nullptr; item = item->parent) {
			if (item->type == in_type) {
				return static_cast<TagType *>(item);
			}
		}
		return nullptr;
	}

	bool _get_theme_font(DefaultFont in_kind, SpanFont &out_font) const;
	void _refresh_themed_font(ItemFont &io_font_item) const;
	int _apply_size_tag(Item *in_item, int in_size);
	SpanFont _find_tag_font(Item *in_item, const SpanFont &in_base);
	SpanFont _find_text_font(Item *in_item, const SpanFont &in_base);
	int _fit_font_size(int in_size, int in_base_size) const;

	Item *_find_indentable(Item *in_item);
	Item *_get_item_at_pos(Item *in_item_from, Item *in_item_to, int in_position);
	void _find_frame(Item *in_item, ItemFrame **out_frame, int *out_line_arg);
	ItemFontSize *_find_font_size(Item *in_item);
	ItemFont *_find_font(Item *in_item);
	int _find_outline_size(Item *in_item, int in_default);
	ItemList *_find_list_item(Item *in_item);
	ItemDropcap *_find_dc_item(Item *in_item);
	void _find_list(Item *in_item, ListNesting &out_nesting);
	int _get_list_row_index(ItemList *in_list, const Item *in_inner_item);
	Item *_find_innermost_leading_indent(Item *in_item);
	float _get_indent_width(Item *in_tag, int in_level, const SpanFont &in_base);
	int _find_margin(Item *in_item, const Ref<Font> &in_base_font, int in_base_font_size);
	PackedFloat32Array _find_tab_stops(Item *in_item);
	HorizontalAlignment _find_alignment(Item *in_item);
	BitField<TextSystem::JustificationFlag> _find_jst_flags(Item *in_item);
	TextSystem::Direction _find_direction(Item *in_item);
	TextSystem::StructuredTextParser _find_stt(Item *in_item);
	String _find_language(Item *in_item);
	Color _find_color(Item *in_item, const Color &in_default_color);
	Color _find_outline_color(Item *in_item, const Color &in_default_color);
	bool _find_underline(Item *in_item, Color *out_color_arg = nullptr);
	bool _find_strikethrough(Item *in_item, Color *out_color_arg = nullptr);
	bool _find_meta(Item *in_item, Variant *out_meta, ItemMeta **out_item = nullptr);
	bool _find_hint(Item *in_item, String *out_description);
	Color _find_bgcolor(Item *in_item);
	Color _find_fgcolor(Item *in_item);
	bool _find_layout_subitem(Item *in_from, Item *in_to);
	void _fetch_item_fx_stack(Item *in_item, Vector<ItemFX *> &out_stack);
	static void _normalize_subtags(Vector<String> &subtags);

	void _update_fx(ItemFrame *in_frame_arg, double in_delta_time);
	void _scroll_changed(double);

	void _drop_line_elements();
	void _on_accessibility_invalidate();
	void _describe_accessibility_actions(const RID &in_element);
	void _update_accessibility_lines(const Rect2 &in_text_rect);
	void _update_accessibility_tree();
	void _on_mouse_exit();
	void _on_resized();
	void _restyle_horizontal_rules();
	void _on_theme_changed();
	void _on_enter_stage();
	void _on_exit_stage();
	void _on_translation_changed();
	void _on_internal_frame();
	void _draw_loading_progress(const Size2 &in_size);
	void _update_scroll_for_visible_characters();
	void _draw_text(const Size2 &in_size);
	bool _find_focused_accessibility_element(RID &out_element) const;
	void _on_draw();
	static bool _is_effect_item(const Item &in_item);
	int _find_first_line(int in_from, int in_to, int in_vofs) const;

	Vector2 last_clamped_mouse_pos;
	Timer *click_select_held = nullptr;
	Vector2 local_mouse_pos;
	bool is_selecting_text = false;
	void _update_selection();

	_FORCE_INLINE_ float _calculate_line_vertical_offset(const Line &in_line) const {
		return in_line.get_height(theme_cache.line_separation, theme_cache.paragraph_separation);
	}

	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	virtual String get_tooltip(const Point2 &in_pos_arg) const override;
	Item *_get_next_item(Item *in_item, bool in_free = false) const;
	Item *_get_prev_item(Item *in_item, bool in_free = false) const;

	Rect2 _get_text_rect() const;
	int _get_wrap_width(const Rect2 &in_text_rect) const;

	void _maximum_size_changed();

	Ref<RichTextEffect> _get_custom_effect_by_code(String in_bbcode_identifier);
	virtual Dictionary parse_expressions_for_values(Vector<String> in_expressions);

	void _invalidate_fonts();

	Size2 _get_image_size(const Ref<Texture2D> &in_image_arg, float in_width_arg = 0, float in_height_arg = 0, const Rect2 &in_region_arg = Rect2());
	Size2 _get_item_image_final_size(ItemImage *in_img, float in_orig_width, float in_base_font_size);

	String _get_prefix(Item *in_item, const ListNesting &in_nesting);
	void _collect_row_tags(ItemList *in_list, int in_row_char_ofs, Vector<Item *> &out_tags);
	void _collect_enclosing_format_tags(const Item *in_item, Vector<Item *> &out_tags);
	void _prefer_prefix_font(ItemFont *in_candidate, ItemFont *&io_chosen);
	void _style_list_prefix(const Vector<Item *> &in_tags, Line &io_row, SpanFont &io_font);
	void _shape_row_prefix(Line &io_row, const ListNesting &in_nesting, int in_base_font_size);
	void _shape_list_prefixes(const ListRun &in_run, ListNesting &io_nesting);
	void _add_list_prefixes(ItemFrame *in_frame_arg, int in_line, Line &out_l_arg, int in_base_font_size);
	void _refresh_span_fonts(const RID &in_text, const SpanFont &in_base);
	void _update_table_line_fonts(ItemTable *in_table, const Ref<Font> &in_base_font, int in_base_font_size);

	static int _find_unquoted(const String &in_src, char32_t in_chr, int in_from);
	static Vector<String> _split_unquoted(const String &in_src, char32_t in_splitter);
	static String _get_tag_value(const String &in_tag);

	void _apply_translation();
	void _reload_text();

	// Visits each shaped paragraph of the main frame with its lock held, after bringing the shaping up to date.
	template <typename Visit>
	void _visit_shaped_lines(Visit &&in_visit) const {
		const_cast<RichTextLabel *>(this)->_validate_line_caches();
		const int end = main->first_invalid_line.load();
		for (int i = 0; i < end; i++) {
			MutexLock lock(main->lines[i].text_buf->get_mutex());
			in_visit(main->lines[i]);
		}
	}
	void _accessibility_scroll_by_page(const Variant &in_data_arg, int in_direction);
	void _accessibility_action_menu(const Variant &in_data_arg);
	void _accessibility_scroll_down(const Variant &in_data_arg);
	void _accessibility_scroll_up(const Variant &in_data_arg);
	void _accessibility_scroll_set(const Variant &in_data_arg);
	void _accessibility_focus_item(const Variant &in_data_arg, uint64_t in_item, bool in_line, bool in_foucs);
	void _accessibility_scroll_to_item(const Variant &in_data_arg, uint64_t in_item);

	// Filled from the theme, so the names match the theme item names.
	struct ThemeCache {
		Ref<StyleBox> normal_style;
		Ref<StyleBox> focus_style;
		int line_separation;
		int paragraph_separation;
		float base_scale = 1.0;

		// One font and size per font tag.
		Ref<Font> normal_font;
		Ref<Font> bold_font;
		Ref<Font> italics_font;
		Ref<Font> bold_italics_font;
		Ref<Font> mono_font;
		int normal_font_size;
		int bold_font_size;
		int italics_font_size;
		int bold_italics_font_size;
		int mono_font_size;

		Color default_color;
		Color font_selected_color;
		Color selection_color;

		int outline_size;
		Color outline_color;
		Color font_outline_color;
		Color font_shadow_color;
		int shadow_outline_size;
		int shadow_offset_x;
		int shadow_offset_y;

		int underline_alpha;
		int strikethrough_alpha;
		int text_highlight_h_padding;
		int text_highlight_v_padding;
		Ref<Texture2D> horizontal_rule;

		int table_h_separation;
		int table_v_separation;
		Color table_odd_row_bg;
		Color table_even_row_bg;
		Color table_border;

		Ref<StyleBox> progress_bg_style;
		Ref<StyleBox> progress_fg_style;
	} theme_cache;

public:
	RichTextLabel(const String &in_text = String());
	~RichTextLabel();

	/* The text as a whole. */
	void set_text(const String &in_bbcode);
	String get_text() const { return text; }
	void set_use_bbcode(bool in_enable);
	bool is_using_bbcode() const { return use_bbcode; }
	void parse_bbcode(const String &in_bbcode);
	void append_text(const String &in_bbcode);
	String get_parsed_text() const;
	void clear();

	/* Content added at the end of the document. */
	void add_text(const String &in_text);
	void add_newline();
	void add_hr(int in_width_arg = 90, int in_height_arg = 2, const Color &in_color = Color(1.0, 1.0, 1.0), HorizontalAlignment in_alignment = HORIZONTAL_ALIGNMENT_LEFT, bool in_width_in_percent = true, bool in_height_in_percent = false);
	void add_image(const Ref<Texture2D> &in_image_arg, float in_width_arg = 0, float in_height_arg = 0, const Color &in_color = Color(1.0, 1.0, 1.0), InlineAlignment in_alignment = INLINE_ALIGNMENT_CENTER, const Rect2 &in_region_arg = Rect2(), const Variant &in_key = Variant(), bool in_pad = false, const String &in_tooltip = String(), ImageUnit in_width_unit = IMAGE_UNIT_PIXEL, ImageUnit in_height_unit = IMAGE_UNIT_PIXEL, const String &in_alt_text = String());
	void update_image(const Variant &in_key, BitField<ImageUpdateMask> in_mask_arg, const Ref<Texture2D> &in_image_arg, float in_width_arg = 0, float in_height_arg = 0, const Color &in_color = Color(1.0, 1.0, 1.0), InlineAlignment in_alignment = INLINE_ALIGNMENT_CENTER, const Rect2 &in_region_arg = Rect2(), bool in_pad = false, const String &in_tooltip = String(), ImageUnit in_width_unit = IMAGE_UNIT_PIXEL, ImageUnit in_height_unit = IMAGE_UNIT_PIXEL);
	bool remove_paragraph(int in_paragraph, bool in_no_invalidate = false);
	bool invalidate_paragraph(int in_paragraph);

	/* Tags. Each push opens one and `pop` closes the innermost. */
	void push_font(const Ref<Font> &in_font, int in_size_arg = 0);
	void push_font_size(int in_font_size);
	void push_normal();
	void push_bold();
	void push_italics();
	void push_bold_italics();
	void push_mono();
	void _push_def_font(DefaultFont in_def_font);
	void _push_def_font_var(DefaultFont in_def_font, const Ref<Font> &in_font, int in_size_arg = -1);
	void push_dropcap(const String &in_string_arg, const Ref<Font> &in_font, int in_size_arg, const Rect2 &in_dropcap_margins = Rect2(), const Color &in_color = Color(1, 1, 1), int in_ol_size = 0, const Color &in_ol_color = Color(0, 0, 0, 0));
	void push_color(const Color &in_color);
	void push_outline_color(const Color &in_color);
	void push_outline_size(int in_font_size);
	void push_bgcolor(const Color &in_color);
	void push_fgcolor(const Color &in_color);
	void push_underline(const Color &in_color = Color(0, 0, 0, 0));
	void push_strikethrough(const Color &in_color = Color(0, 0, 0, 0));
	void push_language(const String &in_language);
	void push_meta(const Variant &in_meta, MetaUnderline in_underline_mode = META_UNDERLINE_ALWAYS, const String &in_tooltip = String());
	void push_hint(const String &in_string_arg);
	void push_paragraph(HorizontalAlignment in_alignment, Control::TextDirection in_direction = Control::TEXT_DIRECTION_INHERITED, const String &in_language = "", TextSystem::StructuredTextParser in_st_parser = TextSystem::STRUCTURED_TEXT_DEFAULT, BitField<TextSystem::JustificationFlag> in_jst_flags = TextSystem::JUSTIFICATION_WORD_BOUND | TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_SKIP_LAST_LINE | TextSystem::JUSTIFICATION_DO_NOT_SKIP_SINGLE_LINE, const PackedFloat32Array &in_tab_stops = PackedFloat32Array());
	void push_indent(int in_level);
	void push_list(int in_level, ListType in_list_arg, bool in_capitalize, const String &in_bullet = String::utf8("•"));
	void push_context();
	void pop();
	void pop_context();
	void pop_all();

	/* Animated tags. */
	void push_fade(int in_start_index, int in_length_arg);
	void push_shake(int in_strength, float in_rate, bool in_connected);
	void push_wave(float in_frequency, float in_amplitude, bool in_connected);
	void push_tornado(float in_frequency, float in_radius, bool in_connected);
	void push_rainbow(float in_saturation, float in_value, float in_frequency, float in_speed);
	void push_pulse(const Color &in_color, float in_frequency, float in_ease);
	void push_customfx(Ref<RichTextEffect> in_custom_effect, Dictionary in_environment);
	void set_effects(const Array &in_effects);
	Array get_effects() { return Array(custom_effects); }
	void install_effect(const Variant effect);
	void reload_effects();

	/* Tables. These apply to the table or cell that is open. */
	void push_table(int in_columns, InlineAlignment in_alignment = INLINE_ALIGNMENT_TOP, int in_align_to_row = -1, const String &in_name_arg = String());
	void push_cell();
	int get_current_table_column() const;
	void set_table_column_expand(int in_column, bool in_expand, int in_ratio = 1, bool in_shrink = true);
	void set_table_column_name(int in_column, const String &in_name_arg);
	void set_cell_row_background_color(const Color &in_odd_row_bg, const Color &in_even_row_bg);
	void set_cell_border_color(const Color &in_color);
	void set_cell_size_override(const Size2 &in_min_size, const Size2 &in_max_size);
	void set_cell_padding(const Rect2 &in_padding_arg);

	/* Default layout. */
	void set_horizontal_alignment(HorizontalAlignment in_alignment);
	HorizontalAlignment get_horizontal_alignment() const { return default_alignment; }
	void set_vertical_alignment(VerticalAlignment in_alignment);
	VerticalAlignment get_vertical_alignment() const { return vertical_alignment; }
	void set_justification_flags(BitField<TextSystem::JustificationFlag> in_flags_arg);
	BitField<TextSystem::JustificationFlag> get_justification_flags() const { return default_jst_flags; }
	void set_tab_stops(const PackedFloat32Array &in_tab_stops);
	PackedFloat32Array get_tab_stops() const { return default_tab_stops; }
	void set_tab_size(int in_spaces);
	int get_tab_size() const { return tab_size; }
	void set_autowrap_mode(TextSystem::AutowrapMode in_mode);
	TextSystem::AutowrapMode get_autowrap_mode() const { return autowrap_mode; }
	void set_autowrap_trim_flags(BitField<TextSystem::LineBreakFlag> in_flags_arg);
	BitField<TextSystem::LineBreakFlag> get_autowrap_trim_flags() const { return autowrap_flags_trim; }
	void set_text_direction(TextDirection in_text_direction);
	TextDirection get_text_direction() const { return text_direction; }
	void set_language(const String &in_language);
	String get_language() const { return language; }
	void set_structured_text_bidi_override(TextSystem::StructuredTextParser in_parser);
	TextSystem::StructuredTextParser get_structured_text_bidi_override() const { return st_parser; }
	void set_structured_text_bidi_override_options(const Array &in_args);
	Array get_structured_text_bidi_override_options() const { return Array(st_args); }

	/* Sizing. */
	virtual Size2 get_minimum_size() const override;
	void set_fit_content(bool in_enabled);
	bool is_fit_content_enabled() const { return fit_content; }
	void set_resize_font_to_fit(bool in_enabled);
	bool is_resize_font_to_fit_enabled() const { return resize_font_to_fit; }
	void set_minimum_font_size(int in_size_arg);
	int get_minimum_font_size() const { return minimum_font_size; }
	void set_maximum_font_size(int in_size_arg);
	int get_maximum_font_size() const { return maximum_font_size; }
	int get_rendered_font_size() const { return current_fitted_font_size; }

	/* Links and decoration. */
	void set_meta_underline(bool in_underline);
	bool is_meta_underlined() const { return underline_meta; }
	void set_hint_underline(bool in_underline);
	bool is_hint_underlined() const { return underline_hint; }

	/* Partial reveal. */
	void set_visible_characters(int in_visible);
	int get_visible_characters() const { return visible_characters; }
	void set_visible_ratio(float in_ratio);
	float get_visible_ratio() const { return visible_ratio; }
	void set_visible_characters_behavior(TextSystem::VisibleCharactersBehavior in_behavior);
	TextSystem::VisibleCharactersBehavior get_visible_characters_behavior() const { return visible_chars_behavior; }

	/* Measurements of the shaped text. */
	int get_total_character_count() const;
	int get_total_glyph_count() const;
	int get_character_line(int in_char);
	int get_character_paragraph(int in_char);
	int get_paragraph_count() const { return main->lines.size(); }
	int get_visible_paragraph_count() const;
	float get_paragraph_offset(int in_paragraph);
	int get_line_count() const;
	int get_visible_line_count() const;
	float get_line_offset(int in_line);
	Vector2i get_line_range(int in_line);
	int get_line_height(int in_line) const;
	int get_line_width(int in_line) const;
	int get_content_height() const;
	int get_content_width() const;
	Rect2i get_visible_content_rect() const { return visible_rect; }

	/* Scrolling. */
	VScrollBar *get_v_scroll_bar() { return vscroll; }
	void set_offset(int in_pixel);
	void scroll_to_line(int in_line);
	void scroll_to_paragraph(int in_paragraph);
	void scroll_to_selection();
	void set_scroll_active(bool in_active);
	bool is_scroll_active() const { return scroll_active; }
	void set_scroll_follow(bool in_follow);
	bool is_scroll_following() const { return scroll_follow; }
	void set_scroll_follow_visible_characters(bool in_follow);
	bool is_scroll_following_visible_characters() const { return scroll_follow_visible_characters; }

	/* Selection and search. */
	void set_selection_enabled(bool in_enabled);
	bool is_selection_enabled() const { return selection.enabled; }
	void select_all();
	void deselect();
	int get_selection_from() const;
	int get_selection_to() const;
	float get_selection_line_offset() const;
	String get_selected_text() const;
	bool search(const String &in_string_arg, bool in_from_selection = false, bool in_search_previous = false);
	_FORCE_INLINE_ void set_selection_modifier(const Callable &in_modifier) { selection_modifier = in_modifier; }
	void set_deselect_on_focus_loss_enabled(const bool in_enabled);
	bool is_deselect_on_focus_loss_enabled() const { return deselect_on_focus_loss_enabled; }
	void set_drag_and_drop_selection_enabled(const bool in_enabled) { drag_and_drop_selection_enabled = in_enabled; }
	bool is_drag_and_drop_selection_enabled() const { return drag_and_drop_selection_enabled; }

	/* Input and accessibility. */
	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg) const override;
	virtual Variant get_drag_data(const Point2 &in_point) override;
	virtual RID get_focused_accessibility_element() const override;
	PackedStringArray get_accessibility_configuration_warnings() const override;
	void set_shortcut_keys_enabled(bool in_enabled) { shortcut_keys_enabled = in_enabled; }
	bool is_shortcut_keys_enabled() const { return shortcut_keys_enabled; }
	void set_context_menu_enabled(bool in_enabled) { context_menu_enabled = in_enabled; }
	bool is_context_menu_enabled() const { return context_menu_enabled; }
	PopupMenu *get_menu() const;
	bool is_menu_visible() const;
	void menu_option(int in_option);

	/* Which kinds of path the tags may load from. */
	BitField<ResourceAccessFlag> get_resource_access_flags() const { return access_flags; }
	void set_resource_access_flags(BitField<ResourceAccessFlag> in_flags_arg);

	/* The worker thread. */
	void set_threaded(bool in_threaded);
	bool is_threaded() const { return threaded; }
	void set_progress_bar_delay(int in_delay_ms) { progress_delay = in_delay_ms; }
	int get_progress_bar_delay() const { return progress_delay; }
	int get_pending_paragraphs() const;
	bool is_finished() const;
	bool is_updating() const;
	void wait_until_finished();
};

DECLARE_VARIANT_ENUM(RichTextLabel::ListType);
DECLARE_VARIANT_ENUM(RichTextLabel::MenuItems);
DECLARE_VARIANT_ENUM(RichTextLabel::MetaUnderline);
DECLARE_VARIANT_BITFIELD(RichTextLabel::ImageUpdateMask);
DECLARE_VARIANT_BITFIELD(RichTextLabel::ResourceAccessFlag);
DECLARE_VARIANT_ENUM(RichTextLabel::ImageUnit);
