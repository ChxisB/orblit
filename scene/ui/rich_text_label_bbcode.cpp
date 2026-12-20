/**************************************************************************/
/*  rich_text_label_bbcode.cpp                                            */

#include "core/io/resource_loader.h"
#include "scene/resources/font.h"
#include "scene/ui/rich_text_effect.h"
#include "scene/ui/rich_text_label.h"
#include "systems/text/text_system.h"

namespace rich_text_bbcode {

using OptionMap = HashMap<String, String>;

/* A word a tag value may use, with an optional short spelling. */
struct Word {
	const char *long_name;
	const char *short_name;
	int value;
};

struct WordList {
	const Word *words;
	int count;
};

template <size_t N>
constexpr WordList list_of(const Word (&in_words)[N]) {
	return { in_words, int(N) };
}

int find_word(const WordList &in_list, const String &in_text, int in_fallback) {
	for (int i = 0; i < in_list.count; i++) {
		const Word &word = in_list.words[i];
		if (in_text == word.long_name || (word.short_name != nullptr && in_text == word.short_name)) {
			return word.value;
		}
	}
	return in_fallback;
}

const Word ALIGNMENT_WORDS[] = {
	{ "left", "l", HORIZONTAL_ALIGNMENT_LEFT },
	{ "center", "c", HORIZONTAL_ALIGNMENT_CENTER },
	{ "right", "r", HORIZONTAL_ALIGNMENT_RIGHT },
	{ "fill", "f", HORIZONTAL_ALIGNMENT_FILL },
};
/* Paragraph tags accept all four words. Horizontal rules have no fill. */
constexpr WordList PARAGRAPH_ALIGNMENTS = list_of(ALIGNMENT_WORDS);
constexpr WordList RULE_ALIGNMENTS = { ALIGNMENT_WORDS, 3 };

const Word DIRECTION_WORDS[] = {
	{ "auto", "a", Control::TEXT_DIRECTION_AUTO },
	{ "ltr", "l", Control::TEXT_DIRECTION_LTR },
	{ "rtl", "r", Control::TEXT_DIRECTION_RTL },
};
constexpr WordList DIRECTIONS = list_of(DIRECTION_WORDS);

const Word BIDI_PARSER_WORDS[] = {
	{ "default", "d", TextSystem::STRUCTURED_TEXT_DEFAULT },
	{ "uri", "u", TextSystem::STRUCTURED_TEXT_URI },
	{ "file", "f", TextSystem::STRUCTURED_TEXT_FILE },
	{ "email", "e", TextSystem::STRUCTURED_TEXT_EMAIL },
	{ "list", "l", TextSystem::STRUCTURED_TEXT_LIST },
	{ "source_code", "s", TextSystem::STRUCTURED_TEXT_SOURCE_CODE },
	{ "custom", "c", TextSystem::STRUCTURED_TEXT_CUSTOM },
};
constexpr WordList BIDI_PARSERS = list_of(BIDI_PARSER_WORDS);

const Word JUSTIFICATION_WORDS[] = {
	{ "kashida", "k", TextSystem::JUSTIFICATION_KASHIDA },
	{ "word", "w", TextSystem::JUSTIFICATION_WORD_BOUND },
	{ "trim", "tr", TextSystem::JUSTIFICATION_TRIM_EDGE_SPACES },
	{ "after_last_tab", "lt", TextSystem::JUSTIFICATION_AFTER_LAST_TAB },
	{ "skip_last", "sl", TextSystem::JUSTIFICATION_SKIP_LAST_LINE },
	{ "skip_last_with_chars", "sv", TextSystem::JUSTIFICATION_SKIP_LAST_LINE_WITH_VISIBLE_CHARS },
	{ "do_not_skip_single", "ns", TextSystem::JUSTIFICATION_DO_NOT_SKIP_SINGLE_LINE },
};
constexpr WordList JUSTIFICATIONS = list_of(JUSTIFICATION_WORDS);

const Word UNDERLINE_WORDS[] = {
	{ "never", nullptr, RichTextLabel::META_UNDERLINE_NEVER },
	{ "always", nullptr, RichTextLabel::META_UNDERLINE_ALWAYS },
	{ "hover", nullptr, RichTextLabel::META_UNDERLINE_ON_HOVER },
};
constexpr WordList META_UNDERLINES = list_of(UNDERLINE_WORDS);

/* A bare inline alignment: the image or table sits on one side of the line. */
const Word SIDE_WORDS[] = {
	{ "top", "t", INLINE_ALIGNMENT_TOP },
	{ "center", "c", INLINE_ALIGNMENT_CENTER },
	{ "bottom", "b", INLINE_ALIGNMENT_BOTTOM },
};
constexpr WordList SIDES = list_of(SIDE_WORDS);

/* A pair gives the part of the item that is aligned, then the part of the line it is aligned to. */
const Word TABLE_ANCHOR_WORDS[] = {
	{ "top", "t", INLINE_ALIGNMENT_TOP_TO },
	{ "center", "c", INLINE_ALIGNMENT_CENTER_TO },
	{ "baseline", "l", INLINE_ALIGNMENT_BASELINE_TO },
	{ "bottom", "b", INLINE_ALIGNMENT_BOTTOM_TO },
};
constexpr WordList TABLE_ANCHORS = list_of(TABLE_ANCHOR_WORDS);

const Word IMAGE_ANCHOR_WORDS[] = {
	{ "top", "t", INLINE_ALIGNMENT_TOP_TO },
	{ "center", "c", INLINE_ALIGNMENT_CENTER_TO },
	{ "bottom", "b", INLINE_ALIGNMENT_BOTTOM_TO },
};
constexpr WordList IMAGE_ANCHORS = list_of(IMAGE_ANCHOR_WORDS);

const Word LINE_TARGET_WORDS[] = {
	{ "top", "t", INLINE_ALIGNMENT_TO_TOP },
	{ "center", "c", INLINE_ALIGNMENT_TO_CENTER },
	{ "baseline", "l", INLINE_ALIGNMENT_TO_BASELINE },
	{ "bottom", "b", INLINE_ALIGNMENT_TO_BOTTOM },
};
constexpr WordList LINE_TARGETS = list_of(LINE_TARGET_WORDS);

struct ListKind {
	const char *tag;
	RichTextLabel::ListType type;
	bool capitalize;
};

const ListKind NUMBERED_LISTS[] = {
	{ "ol", RichTextLabel::LIST_NUMBERS, false },
	{ "ol type=1", RichTextLabel::LIST_NUMBERS, false },
	{ "ol type=a", RichTextLabel::LIST_LETTERS, false },
	{ "ol type=A", RichTextLabel::LIST_LETTERS, true },
	{ "ol type=i", RichTextLabel::LIST_ROMAN, false },
	{ "ol type=I", RichTextLabel::LIST_ROMAN, true },
};

/* Tags that only insert one character. */
struct Mark {
	const char *tag;
	char32_t character;
};

const Mark MARKS[] = {
	{ "lb", U'[' },
	{ "rb", U']' },
	{ "lrm", 0x200E },
	{ "rlm", 0x200F },
	{ "lre", 0x202A },
	{ "rle", 0x202B },
	{ "lro", 0x202D },
	{ "rlo", 0x202E },
	{ "pdf", 0x202C },
	{ "alm", 0x061C },
	{ "lri", 0x2066 },
	{ "rli", 0x2067 },
	{ "fsi", 0x2068 },
	{ "pdi", 0x2069 },
	{ "zwj", 0x200D },
	{ "zwnj", 0x200C },
	{ "wj", 0x2060 },
	{ "shy", 0x00AD },
};

/* The font spacings a `[font]` tag can set, by long and short option name. */
struct SpacingOption {
	const char *name;
	const char *alias;
	TextSystem::SpacingType type;
};

const SpacingOption SPACING_OPTIONS[] = {
	{ "glyph_spacing", "gl", TextSystem::SPACING_GLYPH },
	{ "space_spacing", "sp", TextSystem::SPACING_SPACE },
	{ "top_spacing", "top", TextSystem::SPACING_TOP },
	{ "bottom_spacing", "bt", TextSystem::SPACING_BOTTOM },
};

/* The pieces of one `[tag ...]`. */
struct Tag {
	String text; // Everything between the brackets.
	String name; // The first word without its `=value`.
	String value; // The `=value` of the first word.
	Vector<String> parts; // The text split at unquoted spaces.
	OptionMap options; // The `key=value` words after the first word.
	int begin = 0; // Index of the opening bracket.
	int end = 0; // Index of the closing bracket.
};

const String *find_option(const OptionMap &in_options, const char *in_name, const char *in_alias = nullptr) {
	OptionMap::ConstIterator found = in_options.find(in_name);
	if (!found && in_alias != nullptr) {
		found = in_options.find(in_alias);
	}
	return found ? &found->value : nullptr;
}

int option_int(const OptionMap &in_options, const char *in_name, int in_fallback, const char *in_alias = nullptr) {
	const String *value = find_option(in_options, in_name, in_alias);
	return value ? value->to_int() : in_fallback;
}

float option_float(const OptionMap &in_options, const char *in_name, float in_fallback, const char *in_alias = nullptr) {
	const String *value = find_option(in_options, in_name, in_alias);
	return value ? value->to_float() : in_fallback;
}

Color option_color(const OptionMap &in_options, const char *in_name, const Color &in_fallback, const char *in_alias = nullptr) {
	const String *value = find_option(in_options, in_name, in_alias);
	return value ? Color::from_string(*value, in_fallback) : in_fallback;
}

/* A size that is either a number of pixels or a percentage. */
struct Length {
	int amount;
	bool percent;
};

Length option_length(const OptionMap &in_options, const char *in_name, const Length &in_fallback) {
	const String *value = find_option(in_options, in_name);
	return value ? Length{ int(value->to_int()), value->ends_with("%") } : in_fallback;
}

/* Reads four numbers as a rectangle. Anything else leaves the rectangle alone. */
bool read_rect(const Vector<String> &in_parts, Rect2 &out_rect) {
	if (in_parts.size() != 4) {
		return false;
	}
	out_rect = Rect2(in_parts[0].to_float(), in_parts[1].to_float(), in_parts[2].to_float(), in_parts[3].to_float());
	return true;
}

/* An image size part: a number with the unit it was written in. */
struct Dimension {
	float amount = 0;
	RichTextLabel::ImageUnit unit = RichTextLabel::IMAGE_UNIT_PIXEL;
};

struct ImageSize {
	Dimension width;
	Dimension height;
};

/* Reads `20` or `20%` from the value of an `[img=WxH]` tag. */
Dimension dimension_from_value(const String &in_text) {
	return { float(in_text.to_float()), in_text.ends_with("%") ? RichTextLabel::IMAGE_UNIT_PERCENT : RichTextLabel::IMAGE_UNIT_PIXEL };
}

/* Reads `20`, `20%` or `20em` from a `width` or `height` option. */
Dimension dimension_from_option(const String &in_text) {
	if (in_text.ends_with("%")) {
		return { float(in_text.trim_suffix("%").to_float()), RichTextLabel::IMAGE_UNIT_PERCENT };
	}
	if (in_text.ends_with("em")) {
		return { float(in_text.trim_suffix("em").to_float()), RichTextLabel::IMAGE_UNIT_EM };
	}
	return { float(in_text.to_float()), RichTextLabel::IMAGE_UNIT_PIXEL };
}

/* `[img=20]` sets the width, `[img=20x10]` sets both. */
ImageSize image_size_from_value(const String &in_value) {
	const int separator = in_value.find_char('x');
	if (separator == -1) {
		return { dimension_from_value(in_value), Dimension() };
	}
	return { dimension_from_value(in_value.substr(0, separator)), dimension_from_value(in_value.substr(separator + 1)) };
}

/* Picks the alignment words that start at `in_first` in a tag value split at commas. */
int pick_inline_alignment(const Vector<String> &in_parts, int in_first, const WordList &in_anchors, int in_fallback) {
	int alignment = in_fallback;
	if (in_parts.size() > in_first + 1) {
		alignment = find_word(in_anchors, in_parts[in_first], alignment);
		alignment |= find_word(LINE_TARGETS, in_parts[in_first + 1], 0);
	} else if (in_parts.size() > in_first) {
		alignment = find_word(SIDES, in_parts[in_first], alignment);
	}
	return alignment;
}

/* Feature and variation lists look like `name=value,name`. Entries with more than one `=` are dropped. */
struct NamedValue {
	String name;
	String value;
	bool has_value;
};

Vector<NamedValue> read_named_values(const Vector<String> &in_entries) {
	Vector<NamedValue> values;
	for (const String &entry : in_entries) {
		Vector<String> pieces = entry.split("=");
		for (String &piece : pieces) {
			piece = piece.unquote();
		}
		if (pieces.size() == 2) {
			values.push_back({ pieces[0], pieces[1], true });
		} else if (pieces.size() == 1) {
			values.push_back({ pieces[0], String(), false });
		}
	}
	return values;
}

} // namespace rich_text_bbcode

/* Walks one BBCode string and turns each tag into calls on the label. */
struct RichTextLabel::BBCodeParser {
	using Tag = rich_text_bbcode::Tag;
	using OptionMap = rich_text_bbcode::OptionMap;
	using Handler = void (BBCodeParser::*)(const Tag &in_tag);

	enum class Match {
		EXACT, // The whole tag text.
		PREFIX, // The start of the tag text.
		NAME, // The first word, before any `=value`.
	};

	struct Rule {
		Match match;
		const char *text;
		Handler handler;
	};

	/* The font a `[font]` or `[otf]` tag builds on. */
	struct BaseFont {
		Ref<Font> font;
		DefaultFont def_font;
	};

	RichTextLabel &label;
	String bbcode;
	int pos = 0;
	bool in_bold = false;
	bool in_italics = false;
	bool after_list_open_tag = false;
	bool after_list_close_tag = false;

	BBCodeParser(RichTextLabel &in_label, const String &in_bbcode) :
			label(in_label), bbcode(in_bbcode) {}

	void run();
	Tag read_tag(int in_begin, int in_end) const;
	void close_tag(const Tag &in_tag, String in_text);
	void open_tag(const Tag &in_tag, String in_text);
	void dispatch(const Tag &in_tag);
	void use_custom_effect(const Tag &in_tag);
	bool insert_mark(const Tag &in_tag);

	/* The tag is a single step: move past it. */
	void skip_tag(const Tag &in_tag) { pos = in_tag.end + 1; }
	/* The tag opens something that a closing tag with `in_name` ends later. */
	void open_block(const Tag &in_tag, const String &in_name);
	/* The tag owns the text up to the next bracket and the closing tag is not required to pop. */
	int read_body(const Tag &in_tag, String &out_body) const;

	template <typename T>
	Ref<T> load_allowed(const String &in_path, const char *in_type) const;
	BaseFont find_base_font() const;
	void replace_font(const String &in_path, BaseFont &io_base) const;
	void push_variation(const Ref<FontVariation> &in_variation, const BaseFont &in_base, int in_size);

	void handle_bold(const Tag &in_tag);
	void handle_italics(const Tag &in_tag);
	void handle_code(const Tag &in_tag);
	void handle_table(const Tag &in_tag);
	void handle_cell(const Tag &in_tag);
	void handle_cell_ratio(const Tag &in_tag);
	void handle_cell_options(const Tag &in_tag);
	void handle_underline(const Tag &in_tag);
	void handle_strikethrough(const Tag &in_tag);
	void handle_char(const Tag &in_tag);
	void handle_aligned_paragraph(const Tag &in_tag);
	void handle_bullet_list(const Tag &in_tag);
	void handle_bullet_list_options(const Tag &in_tag);
	void handle_numbered_list(const Tag &in_tag);
	void handle_indent(const Tag &in_tag);
	void handle_language(const Tag &in_tag);
	void handle_break(const Tag &in_tag);
	void handle_paragraph(const Tag &in_tag);
	void handle_paragraph_options(const Tag &in_tag);
	void handle_url(const Tag &in_tag);
	void handle_url_options(const Tag &in_tag);
	void handle_url_value(const Tag &in_tag);
	void handle_hint(const Tag &in_tag);
	void handle_dropcap(const Tag &in_tag);
	void handle_rule(const Tag &in_tag);
	void handle_image(const Tag &in_tag);
	void handle_color(const Tag &in_tag);
	void handle_outline_color(const Tag &in_tag);
	void handle_font_size(const Tag &in_tag);
	void handle_features(const Tag &in_tag);
	void handle_font(const Tag &in_tag);
	void handle_outline_size(const Tag &in_tag);
	void handle_fade(const Tag &in_tag);
	void handle_shake(const Tag &in_tag);
	void handle_wave(const Tag &in_tag);
	void handle_tornado(const Tag &in_tag);
	void handle_rainbow(const Tag &in_tag);
	void handle_pulse(const Tag &in_tag);
	void handle_bgcolor(const Tag &in_tag);
	void handle_fgcolor(const Tag &in_tag);

	void apply_cell_style(const OptionMap &in_options);
	void apply_font_spacing(const OptionMap &in_options, const Ref<FontVariation> &in_variation);
	void apply_font_axes(const OptionMap &in_options, const Ref<FontVariation> &in_variation);
	void add_image_from_tag(const Tag &in_tag, const Ref<Texture2D> &in_texture, int in_alignment);
};

void RichTextLabel::BBCodeParser::run() {
	while (pos <= bbcode.length()) {
		int begin = bbcode.find_char('[', pos);
		if (begin < 0) {
			begin = bbcode.length();
		}

		String segment = begin > pos ? bbcode.substr(pos, begin - pos) : "";

		// The newline right after a list tag is added back where it is needed.
		if (after_list_close_tag || after_list_open_tag) {
			segment = segment.trim_prefix("\n");
		}

		if (begin == bbcode.length()) {
			// An unclosed list tag still gets one item.
			if (segment.is_empty() && after_list_open_tag) {
				segment = "\n";
			}
			if (!segment.is_empty()) {
				label.add_text(segment);
			}
			return;
		}

		const int end = _find_unquoted(bbcode, ']', begin + 1);
		if (end == -1) {
			label.add_text(segment + bbcode.substr(begin));
			return;
		}

		const Tag tag = read_tag(begin, end);
		if (tag.text.begins_with("/") && !label.tag_stack.is_empty()) {
			close_tag(tag, segment);
		} else {
			open_tag(tag, segment);
		}
	}
}

RichTextLabel::BBCodeParser::Tag RichTextLabel::BBCodeParser::read_tag(int in_begin, int in_end) const {
	Tag tag;
	tag.begin = in_begin;
	tag.end = in_end;
	tag.text = bbcode.substr(in_begin + 1, in_end - in_begin - 1);
	tag.parts = _split_unquoted(tag.text, ' ');

	if (tag.parts.is_empty()) {
		tag.name = tag.text;
	} else {
		tag.name = tag.parts[0];
		for (int i = 1; i < tag.parts.size(); i++) {
			const String &word = tag.parts[i];
			const int equals = word.find_char('=');
			if (equals > -1) {
				tag.options[word.substr(0, equals)] = word.substr(equals + 1).unquote();
			}
		}
	}

	const int value_start = tag.name.find_char('=');
	if (value_start > -1) {
		tag.value = tag.name.substr(value_start + 1);
		tag.name = tag.name.substr(0, value_start);
	}
	return tag;
}

void RichTextLabel::BBCodeParser::close_tag(const Tag &in_tag, String in_text) {
	const String &open_name = label.tag_stack.front()->get();
	const bool matches = open_name == in_tag.text.substr(1);

	if (open_name == "b") {
		in_bold = false;
	}
	if (open_name == "i") {
		in_italics = false;
	}

	if (!matches) {
		// The stray tag stays as text. Its closing bracket is read as text on the next round.
		label.add_text(in_text + "[" + in_tag.text);
		after_list_open_tag = false;
		after_list_close_tag = false;
		pos = in_tag.end;
		return;
	}

	if (in_text.is_empty() && after_list_open_tag) {
		in_text = "\n"; // An empty list still has one item.
	}
	after_list_open_tag = false;

	if (in_tag.text == "/ol" || in_tag.text == "/ul") {
		if (!in_text.is_empty()) {
			// The last item wraps at the end of the list.
			if (!in_text.ends_with("\n")) {
				in_text += "\n";
			}
		} else if (!after_list_close_tag) {
			in_text = "\n"; // The innermost list item wraps at the end of its list.
		}
		after_list_close_tag = true;
	} else {
		after_list_close_tag = false;
	}

	if (!in_text.is_empty()) {
		label.add_text(in_text);
	}

	label.tag_stack.pop_front();
	pos = in_tag.end + 1;
	// Images and drop caps are not entered, so there is nothing to leave.
	if (in_tag.text != "/img" && in_tag.text != "/dropcap") {
		label.pop();
	}
}

void RichTextLabel::BBCodeParser::open_tag(const Tag &in_tag, String in_text) {
	const bool starts_list = in_tag.text == "ol" || in_tag.text.begins_with("ol ") || in_tag.text == "ul" || in_tag.text.begins_with("ul ");
	if (starts_list) {
		if (in_text.is_empty() && after_list_open_tag) {
			in_text = "\n"; // Every list starts with an item.
		}
		after_list_open_tag = true;
	} else {
		after_list_open_tag = false;
	}
	if (!in_text.is_empty()) {
		label.add_text(in_text);
	}
	after_list_close_tag = false;

	dispatch(in_tag);
}

void RichTextLabel::BBCodeParser::open_block(const Tag &in_tag, const String &in_name) {
	pos = in_tag.end + 1;
	label.tag_stack.push_front(in_name);
}

int RichTextLabel::BBCodeParser::read_body(const Tag &in_tag, String &out_body) const {
	int body_end = bbcode.find_char('[', in_tag.end);
	if (body_end == -1) {
		body_end = bbcode.length();
	}
	out_body = bbcode.substr(in_tag.end + 1, body_end - in_tag.end - 1);
	return body_end;
}

bool RichTextLabel::BBCodeParser::insert_mark(const Tag &in_tag) {
	for (const rich_text_bbcode::Mark &mark : rich_text_bbcode::MARKS) {
		if (in_tag.text == mark.tag) {
			label.add_text(String::chr(mark.character));
			skip_tag(in_tag);
			return true;
		}
	}
	return false;
}

void RichTextLabel::BBCodeParser::dispatch(const Tag &in_tag) {
	// The first matching row wins, so a longer spelling must come before the prefix it starts with.
	static const Rule RULES[] = {
		{ Match::EXACT, "b", &BBCodeParser::handle_bold },
		{ Match::EXACT, "i", &BBCodeParser::handle_italics },
		{ Match::EXACT, "code", &BBCodeParser::handle_code },
		{ Match::PREFIX, "table=", &BBCodeParser::handle_table },
		{ Match::EXACT, "cell", &BBCodeParser::handle_cell },
		{ Match::PREFIX, "cell=", &BBCodeParser::handle_cell_ratio },
		{ Match::PREFIX, "cell ", &BBCodeParser::handle_cell_options },
		{ Match::EXACT, "u", &BBCodeParser::handle_underline },
		{ Match::PREFIX, "u ", &BBCodeParser::handle_underline },
		{ Match::EXACT, "s", &BBCodeParser::handle_strikethrough },
		{ Match::PREFIX, "s ", &BBCodeParser::handle_strikethrough },
		{ Match::PREFIX, "char=", &BBCodeParser::handle_char },
		{ Match::EXACT, "center", &BBCodeParser::handle_aligned_paragraph },
		{ Match::EXACT, "fill", &BBCodeParser::handle_aligned_paragraph },
		{ Match::EXACT, "left", &BBCodeParser::handle_aligned_paragraph },
		{ Match::EXACT, "right", &BBCodeParser::handle_aligned_paragraph },
		{ Match::EXACT, "ul", &BBCodeParser::handle_bullet_list },
		{ Match::PREFIX, "ul bullet=", &BBCodeParser::handle_bullet_list_options },
		{ Match::EXACT, "ol", &BBCodeParser::handle_numbered_list },
		{ Match::EXACT, "ol type=1", &BBCodeParser::handle_numbered_list },
		{ Match::EXACT, "ol type=a", &BBCodeParser::handle_numbered_list },
		{ Match::EXACT, "ol type=A", &BBCodeParser::handle_numbered_list },
		{ Match::EXACT, "ol type=i", &BBCodeParser::handle_numbered_list },
		{ Match::EXACT, "ol type=I", &BBCodeParser::handle_numbered_list },
		{ Match::EXACT, "indent", &BBCodeParser::handle_indent },
		{ Match::PREFIX, "lang=", &BBCodeParser::handle_language },
		{ Match::EXACT, "br", &BBCodeParser::handle_break },
		{ Match::EXACT, "p", &BBCodeParser::handle_paragraph },
		{ Match::PREFIX, "p ", &BBCodeParser::handle_paragraph_options },
		{ Match::EXACT, "url", &BBCodeParser::handle_url },
		{ Match::PREFIX, "url ", &BBCodeParser::handle_url_options },
		{ Match::PREFIX, "url=", &BBCodeParser::handle_url_value },
		{ Match::PREFIX, "hint=", &BBCodeParser::handle_hint },
		{ Match::PREFIX, "dropcap", &BBCodeParser::handle_dropcap },
		{ Match::PREFIX, "hr", &BBCodeParser::handle_rule },
		{ Match::PREFIX, "img", &BBCodeParser::handle_image },
		{ Match::PREFIX, "color=", &BBCodeParser::handle_color },
		{ Match::PREFIX, "outline_color=", &BBCodeParser::handle_outline_color },
		{ Match::PREFIX, "font_size=", &BBCodeParser::handle_font_size },
		{ Match::PREFIX, "opentype_features=", &BBCodeParser::handle_features },
		{ Match::PREFIX, "otf=", &BBCodeParser::handle_features },
		{ Match::PREFIX, "font", &BBCodeParser::handle_font },
		{ Match::PREFIX, "outline_size=", &BBCodeParser::handle_outline_size },
		{ Match::NAME, "fade", &BBCodeParser::handle_fade },
		{ Match::NAME, "shake", &BBCodeParser::handle_shake },
		{ Match::NAME, "wave", &BBCodeParser::handle_wave },
		{ Match::NAME, "tornado", &BBCodeParser::handle_tornado },
		{ Match::NAME, "rainbow", &BBCodeParser::handle_rainbow },
		{ Match::NAME, "pulse", &BBCodeParser::handle_pulse },
		{ Match::PREFIX, "bgcolor=", &BBCodeParser::handle_bgcolor },
		{ Match::PREFIX, "fgcolor=", &BBCodeParser::handle_fgcolor },
	};

	if (insert_mark(in_tag)) {
		return;
	}
	for (const Rule &rule : RULES) {
		bool matches = false;
		switch (rule.match) {
			case Match::EXACT:
				matches = in_tag.text == rule.text;
				break;
			case Match::PREFIX:
				matches = in_tag.text.begins_with(rule.text);
				break;
			case Match::NAME:
				matches = in_tag.name == rule.text;
				break;
		}
		if (matches) {
			(this->*rule.handler)(in_tag);
			return;
		}
	}
	use_custom_effect(in_tag);
}

void RichTextLabel::BBCodeParser::use_custom_effect(const Tag &in_tag) {
	if (in_tag.parts.is_empty()) {
		label.add_text("[");
		pos = in_tag.begin + 1;
		return;
	}

	Vector<String> expressions = in_tag.parts;
	const String identifier = expressions[0];
	expressions.remove_at(0);
	const Dictionary properties = label.parse_expressions_for_values(expressions);
	const Ref<RichTextEffect> effect = label._get_custom_effect_by_code(identifier);

	if (effect.is_valid()) {
		label.push_customfx(effect, properties);
		open_block(in_tag, identifier);
	} else {
		// An unknown tag is plain text, and the text after its bracket is parsed again.
		label.add_text("[");
		pos = in_tag.begin + 1;
	}
}

template <typename T>
Ref<T> RichTextLabel::BBCodeParser::load_allowed(const String &in_path, const char *in_type) const {
	if (!label._validate_resource_path(in_path)) {
		PRINT_WARNING(vformat("Attempting to open resource \"%s\" outside allowed location set.", in_path));
		return Ref<T>();
	}
	return ResourceLoader::load(in_path, in_type);
}

RichTextLabel::BBCodeParser::BaseFont RichTextLabel::BBCodeParser::find_base_font() const {
	BaseFont base = { label.theme_cache.normal_font, RTL_NORMAL_FONT };
	const ItemFont *enclosing = label._find_font(label.current);
	if (enclosing != nullptr && enclosing->font.is_valid()) {
		base.font = enclosing->font;
		base.def_font = enclosing->def_font;
	}
	return base;
}

void RichTextLabel::BBCodeParser::replace_font(const String &in_path, BaseFont &io_base) const {
	const Ref<Font> found = load_allowed<Font>(in_path, "Font");
	if (found.is_valid()) {
		io_base.font = found;
		io_base.def_font = RTL_CUSTOM_FONT;
	}
}

void RichTextLabel::BBCodeParser::push_variation(const Ref<FontVariation> &in_variation, const BaseFont &in_base, int in_size) {
	if (in_base.def_font != RTL_CUSTOM_FONT) {
		label._push_def_font_var(in_base.def_font, in_variation, in_size);
	} else {
		label.push_font(in_variation, in_size);
	}
}

void RichTextLabel::BBCodeParser::handle_bold(const Tag &in_tag) {
	in_bold = true;
	label._push_def_font(in_italics ? RTL_BOLD_ITALICS_FONT : RTL_BOLD_FONT);
	open_block(in_tag, in_tag.text);
}

void RichTextLabel::BBCodeParser::handle_italics(const Tag &in_tag) {
	in_italics = true;
	label._push_def_font(in_bold ? RTL_BOLD_ITALICS_FONT : RTL_ITALICS_FONT);
	open_block(in_tag, in_tag.text);
}

void RichTextLabel::BBCodeParser::handle_code(const Tag &in_tag) {
	label._push_def_font(RTL_MONO_FONT);
	open_block(in_tag, in_tag.text);
}

void RichTextLabel::BBCodeParser::handle_table(const Tag &in_tag) {
	Vector<String> values = _split_unquoted(_get_tag_value(in_tag.text), U',');
	_normalize_subtags(values);

	const int columns = MAX(1, values.is_empty() ? 1 : values[0].to_int());
	const int alignment = rich_text_bbcode::pick_inline_alignment(values, 1, rich_text_bbcode::TABLE_ANCHORS, INLINE_ALIGNMENT_TOP);
	const int align_to_row = values.size() > 3 ? values[3].to_int() : -1;
	const String *name = rich_text_bbcode::find_option(in_tag.options, "name");

	label.push_table(columns, (InlineAlignment)alignment, align_to_row, name ? *name : String());
	open_block(in_tag, "table");
}

void RichTextLabel::BBCodeParser::handle_cell(const Tag &in_tag) {
	label.push_cell();
	open_block(in_tag, "cell");
}

void RichTextLabel::BBCodeParser::handle_cell_ratio(const Tag &in_tag) {
	const int ratio = MAX(1, _get_tag_value(in_tag.text).to_int());
	label.set_table_column_expand(label.get_current_table_column(), true, ratio);
	label.push_cell();
	open_block(in_tag, "cell");
}

void RichTextLabel::BBCodeParser::handle_cell_options(const Tag &in_tag) {
	const String *expand = rich_text_bbcode::find_option(in_tag.options, "expand");
	if (expand != nullptr) {
		const String *shrink = rich_text_bbcode::find_option(in_tag.options, "shrink");
		const bool shrinks = shrink == nullptr || *shrink == "true";
		label.set_table_column_expand(label.get_current_table_column(), true, MAX(1, expand->to_int()), shrinks);
	}
	label.push_cell();
	apply_cell_style(in_tag.options);
	open_block(in_tag, "cell");
}

void RichTextLabel::BBCodeParser::apply_cell_style(const OptionMap &in_options) {
	const Color none = Color(0, 0, 0, 0);

	if (const String *border = rich_text_bbcode::find_option(in_options, "border")) {
		label.set_cell_border_color(Color::from_string(*border, none));
	}
	if (const String *background = rich_text_bbcode::find_option(in_options, "bg")) {
		Vector<String> colors = _split_unquoted(*background, U',');
		_normalize_subtags(colors);
		if (colors.size() == 2) {
			label.set_cell_row_background_color(Color::from_string(colors[0], none), Color::from_string(colors[1], none));
		} else if (colors.size() == 1) {
			const Color single = Color::from_string(*background, none);
			label.set_cell_row_background_color(single, single);
		}
	}
	if (const String *padding = rich_text_bbcode::find_option(in_options, "padding")) {
		Vector<String> sides = _split_unquoted(*padding, U',');
		_normalize_subtags(sides);
		Rect2 rect;
		if (rich_text_bbcode::read_rect(sides, rect)) {
			label.set_cell_padding(rect);
		}
	}
}

void RichTextLabel::BBCodeParser::handle_underline(const Tag &in_tag) {
	label.push_underline(rich_text_bbcode::option_color(in_tag.options, "color", Color(0, 0, 0, 0)));
	open_block(in_tag, "u");
}

void RichTextLabel::BBCodeParser::handle_strikethrough(const Tag &in_tag) {
	label.push_strikethrough(rich_text_bbcode::option_color(in_tag.options, "color", Color(0, 0, 0, 0)));
	open_block(in_tag, "s");
}

void RichTextLabel::BBCodeParser::handle_char(const Tag &in_tag) {
	label.add_text(String::chr(_get_tag_value(in_tag.text).hex_to_int()));
	skip_tag(in_tag);
}

void RichTextLabel::BBCodeParser::handle_aligned_paragraph(const Tag &in_tag) {
	const int alignment = rich_text_bbcode::find_word(rich_text_bbcode::PARAGRAPH_ALIGNMENTS, in_tag.text, HORIZONTAL_ALIGNMENT_LEFT);
	label.push_paragraph((HorizontalAlignment)alignment, label.text_direction, label.language, label.st_parser, label.default_jst_flags, label.default_tab_stops);
	open_block(in_tag, in_tag.text);
}

void RichTextLabel::BBCodeParser::handle_bullet_list(const Tag &in_tag) {
	label.push_list(1, LIST_DOTS, false);
	open_block(in_tag, in_tag.text);
}

void RichTextLabel::BBCodeParser::handle_bullet_list_options(const Tag &in_tag) {
	label.push_list(1, LIST_DOTS, false, _get_tag_value(in_tag.text));
	open_block(in_tag, "ul");
}

void RichTextLabel::BBCodeParser::handle_numbered_list(const Tag &in_tag) {
	for (const rich_text_bbcode::ListKind &kind : rich_text_bbcode::NUMBERED_LISTS) {
		if (in_tag.text == kind.tag) {
			label.push_list(1, kind.type, kind.capitalize);
			break;
		}
	}
	open_block(in_tag, "ol");
}

void RichTextLabel::BBCodeParser::handle_indent(const Tag &in_tag) {
	label.push_indent(1);
	open_block(in_tag, in_tag.text);
}

void RichTextLabel::BBCodeParser::handle_language(const Tag &in_tag) {
	label.push_language(_get_tag_value(in_tag.text).unquote());
	open_block(in_tag, "lang");
}

void RichTextLabel::BBCodeParser::handle_break(const Tag &in_tag) {
	// A newline starts a new paragraph. A carriage return only breaks the line.
	label.add_text("\r");
	skip_tag(in_tag);
}

void RichTextLabel::BBCodeParser::handle_paragraph(const Tag &in_tag) {
	label.push_paragraph(HORIZONTAL_ALIGNMENT_LEFT);
	open_block(in_tag, "p");
}

void RichTextLabel::BBCodeParser::handle_paragraph_options(const Tag &in_tag) {
	using namespace rich_text_bbcode;
	const OptionMap &options = in_tag.options;

	BitField<TextSystem::JustificationFlag> jst_flags = label.default_jst_flags;
	if (const String *flags = find_option(options, "justification_flags", "jst")) {
		jst_flags = 0;
		for (const String &flag : _split_unquoted(*flags, U',')) {
			jst_flags.set_flag((TextSystem::JustificationFlag)find_word(JUSTIFICATIONS, flag, 0));
		}
	}

	PackedFloat32Array tab_stops = label.default_tab_stops;
	if (const String *stops = find_option(options, "tab_stops")) {
		Vector<String> separators;
		separators.push_back(",");
		separators.push_back(";");
		tab_stops = stops->split_floats_mk(separators);
	}

	int alignment = HORIZONTAL_ALIGNMENT_LEFT;
	if (const String *word = find_option(options, "align")) {
		alignment = find_word(PARAGRAPH_ALIGNMENTS, *word, alignment);
	}
	int direction = Control::TEXT_DIRECTION_INHERITED;
	if (const String *word = find_option(options, "direction", "dir")) {
		direction = find_word(DIRECTIONS, *word, direction);
	}
	int bidi_parser = TextSystem::STRUCTURED_TEXT_DEFAULT;
	if (const String *word = find_option(options, "bidi_override", "st")) {
		bidi_parser = find_word(BIDI_PARSERS, *word, bidi_parser);
	}
	String lang_code = label.language;
	if (const String *word = find_option(options, "language", "lang")) {
		lang_code = *word;
	}

	label.push_paragraph((HorizontalAlignment)alignment, (Control::TextDirection)direction, lang_code, (TextSystem::StructuredTextParser)bidi_parser, jst_flags, tab_stops);
	open_block(in_tag, "p");
}

void RichTextLabel::BBCodeParser::handle_url(const Tag &in_tag) {
	// The link target is the text between the tags.
	String body;
	read_body(in_tag, body);
	label.push_meta(body.unquote(), META_UNDERLINE_ALWAYS);
	open_block(in_tag, in_tag.text);
}

void RichTextLabel::BBCodeParser::handle_url_options(const Tag &in_tag) {
	using namespace rich_text_bbcode;
	int underline = META_UNDERLINE_ALWAYS;
	if (const String *word = find_option(in_tag.options, "underline")) {
		underline = find_word(META_UNDERLINES, *word, underline);
	}
	const String *tooltip = find_option(in_tag.options, "tooltip");
	const String *href = find_option(in_tag.options, "href");

	label.push_meta(href ? *href : String(), (MetaUnderline)underline, tooltip ? *tooltip : String());
	open_block(in_tag, "url");
}

void RichTextLabel::BBCodeParser::handle_url_value(const Tag &in_tag) {
	label.push_meta(_get_tag_value(in_tag.text).unquote(), META_UNDERLINE_ALWAYS);
	open_block(in_tag, "url");
}

void RichTextLabel::BBCodeParser::handle_hint(const Tag &in_tag) {
	label.push_hint(_get_tag_value(in_tag.text).unquote());
	open_block(in_tag, "hint");
}

void RichTextLabel::BBCodeParser::handle_color(const Tag &in_tag) {
	const Color fallback = label.theme_cache.default_color;
	label.push_color(Color::from_string(_get_tag_value(in_tag.text).unquote(), fallback));
	open_block(in_tag, "color");
}

void RichTextLabel::BBCodeParser::handle_outline_color(const Tag &in_tag) {
	const Color fallback = label.theme_cache.default_color;
	label.push_outline_color(Color::from_string(_get_tag_value(in_tag.text).unquote(), fallback));
	open_block(in_tag, "outline_color");
}

void RichTextLabel::BBCodeParser::handle_font_size(const Tag &in_tag) {
	label.push_font_size(_get_tag_value(in_tag.text).to_int());
	open_block(in_tag, "font_size");
}

void RichTextLabel::BBCodeParser::handle_outline_size(const Tag &in_tag) {
	label.push_outline_size(MAX(0, _get_tag_value(in_tag.text).to_int()));
	open_block(in_tag, "outline_size");
}

void RichTextLabel::BBCodeParser::handle_bgcolor(const Tag &in_tag) {
	const Color fallback = label.theme_cache.default_color;
	label.push_bgcolor(Color::from_string(_get_tag_value(in_tag.text).unquote(), fallback));
	open_block(in_tag, "bgcolor");
}

void RichTextLabel::BBCodeParser::handle_fgcolor(const Tag &in_tag) {
	const Color fallback = label.theme_cache.default_color;
	label.push_fgcolor(Color::from_string(_get_tag_value(in_tag.text).unquote(), fallback));
	open_block(in_tag, "fgcolor");
}

void RichTextLabel::BBCodeParser::handle_dropcap(const Tag &in_tag) {
	using namespace rich_text_bbcode;
	const OptionMap &options = in_tag.options;
	const ThemeCache &theme = label.theme_cache;

	Ref<Font> font = theme.normal_font;
	if (const String *path = find_option(options, "font", "f")) {
		const Ref<Font> found = load_allowed<Font>(*path, "Font");
		if (found.is_valid()) {
			font = found;
		}
	}

	Rect2 margins;
	if (const String *value = find_option(options, "margins")) {
		Vector<String> sides = _split_unquoted(*value, U',');
		_normalize_subtags(sides);
		read_rect(sides, margins);
	}

	String letters;
	const int body_end = read_body(in_tag, letters);
	label.push_dropcap(letters, font, option_int(options, "font_size", theme.normal_font_size * 3), margins,
			option_color(options, "color", theme.default_color), option_int(options, "outline_size", theme.outline_size),
			option_color(options, "outline_color", theme.font_outline_color));

	pos = body_end;
	label.tag_stack.push_front(in_tag.name);
}

void RichTextLabel::BBCodeParser::handle_rule(const Tag &in_tag) {
	using namespace rich_text_bbcode;
	int alignment = HORIZONTAL_ALIGNMENT_CENTER;
	if (const String *word = find_option(in_tag.options, "align")) {
		alignment = find_word(RULE_ALIGNMENTS, *word, alignment);
	}
	const Color color = option_color(in_tag.options, "color", label.theme_cache.default_color);
	const Length width = option_length(in_tag.options, "width", { 90, true });
	const Length height = option_length(in_tag.options, "height", { 2, false });

	label.add_hr(width.amount, height.amount, color, (HorizontalAlignment)alignment, width.percent, height.percent);
	skip_tag(in_tag);
}

void RichTextLabel::BBCodeParser::handle_image(const Tag &in_tag) {
	using namespace rich_text_bbcode;
	// `[img=top,bottom]` puts the alignment in the value. Any other value is a size.
	int alignment = INLINE_ALIGNMENT_CENTER;
	if (in_tag.text.begins_with("img=") && !in_tag.parts.is_empty()) {
		Vector<String> words = _split_unquoted(_get_tag_value(in_tag.parts[0]), U',');
		_normalize_subtags(words);
		alignment = pick_inline_alignment(words, 0, IMAGE_ANCHORS, alignment);
	}

	String path;
	const int body_end = read_body(in_tag, path);
	const Ref<Texture2D> texture = load_allowed<Texture2D>(path, "Texture2D");
	if (texture.is_valid()) {
		add_image_from_tag(in_tag, texture, alignment);
	}

	pos = body_end;
	label.tag_stack.push_front(in_tag.name);
}

void RichTextLabel::BBCodeParser::add_image_from_tag(const Tag &in_tag, const Ref<Texture2D> &in_texture, int in_alignment) {
	using namespace rich_text_bbcode;
	const OptionMap &options = in_tag.options;

	Rect2 region;
	if (const String *value = find_option(options, "region")) {
		read_rect(_split_unquoted(*value, U','), region);
	}
	const Color color = option_color(options, "color", Color(1.0, 1.0, 1.0));
	const String *alt_text = find_option(options, "alt");

	int alignment = in_alignment;
	ImageSize size;
	bool pad = false;
	String tooltip;
	if (!in_tag.value.is_empty()) {
		size = image_size_from_value(in_tag.value);
	} else {
		if (const String *value = find_option(options, "align")) {
			Vector<String> words = _split_unquoted(*value, U',');
			_normalize_subtags(words);
			alignment = pick_inline_alignment(words, 0, IMAGE_ANCHORS, alignment);
		}
		if (const String *value = find_option(options, "width")) {
			size.width = dimension_from_option(*value);
		}
		if (const String *value = find_option(options, "height")) {
			size.height = dimension_from_option(*value);
		}
		if (const String *value = find_option(options, "tooltip")) {
			tooltip = *value;
		}
		if (const String *value = find_option(options, "pad")) {
			pad = *value == "true";
		}
	}

	label.add_image(in_texture, size.width.amount, size.height.amount, color, (InlineAlignment)alignment, region, Variant(), pad, tooltip,
			size.width.unit, size.height.unit, alt_text ? *alt_text : String());
}

void RichTextLabel::BBCodeParser::handle_features(const Tag &in_tag) {
	const int equals = in_tag.text.find_char('=');
	Vector<String> entries = in_tag.text.substr(equals + 1).split(",");
	_normalize_subtags(entries);

	Dictionary features;
	for (const rich_text_bbcode::NamedValue &item : rich_text_bbcode::read_named_values(entries)) {
		features[TS->name_to_tag(item.name)] = item.has_value ? item.value.to_int() : 1;
	}

	const BaseFont base = find_base_font();
	Ref<FontVariation> variation;
	variation.instantiate();
	variation->set_base_font(base.font);
	variation->set_opentype_features(features);

	push_variation(variation, base, -1);
	open_block(in_tag, in_tag.text.substr(0, equals));
}

void RichTextLabel::BBCodeParser::handle_font(const Tag &in_tag) {
	using namespace rich_text_bbcode;
	BaseFont base = find_base_font();
	if (in_tag.text.begins_with("font=") && !in_tag.parts.is_empty()) {
		replace_font(_get_tag_value(in_tag.parts[0]).unquote(), base);
	}
	if (const String *path = find_option(in_tag.options, "name", "n")) {
		replace_font(*path, base);
	}

	Ref<FontVariation> variation;
	variation.instantiate();
	apply_font_spacing(in_tag.options, variation);
	apply_font_axes(in_tag.options, variation);
	variation->set_base_font(base.font);

	push_variation(variation, base, option_int(in_tag.options, "size", -1, "s"));
	open_block(in_tag, "font");
}

void RichTextLabel::BBCodeParser::apply_font_spacing(const OptionMap &in_options, const Ref<FontVariation> &in_variation) {
	using namespace rich_text_bbcode;
	for (const SpacingOption &spacing : SPACING_OPTIONS) {
		if (const String *value = find_option(in_options, spacing.name, spacing.alias)) {
			in_variation->set_spacing(spacing.type, value->to_int());
		}
	}
	if (const String *value = find_option(in_options, "embolden", "emb")) {
		in_variation->set_variation_embolden(value->to_float());
	}
	if (const String *value = find_option(in_options, "face_index", "fi")) {
		in_variation->set_variation_face_index(value->to_int());
	}
	if (const String *value = find_option(in_options, "slant", "sln")) {
		in_variation->set_variation_transform(Transform2D(1.0, value->to_float(), 0.0, 1.0, 0.0, 0.0));
	}
}

void RichTextLabel::BBCodeParser::apply_font_axes(const OptionMap &in_options, const Ref<FontVariation> &in_variation) {
	using namespace rich_text_bbcode;
	const String *axes = find_option(in_options, "opentype_variation", "otv");
	if (axes != nullptr && !axes->is_empty()) {
		Dictionary variations;
		for (const NamedValue &item : read_named_values(axes->split(","))) {
			if (item.has_value) {
				variations[TS->name_to_tag(item.name)] = item.value.to_float();
			}
		}
		in_variation->set_variation_opentype(variations);
	}

	const String *features = find_option(in_options, "opentype_features", "otf");
	if (features != nullptr && !features->is_empty()) {
		Dictionary enabled;
		for (const NamedValue &item : read_named_values(features->split(","))) {
			if (item.has_value) {
				enabled[TS->name_to_tag(item.name)] = item.value.to_float();
			} else {
				enabled[TS->name_to_tag(item.name)] = 1;
			}
		}
		in_variation->set_opentype_features(enabled);
	}
}

void RichTextLabel::BBCodeParser::handle_fade(const Tag &in_tag) {
	using namespace rich_text_bbcode;
	label.push_fade(option_int(in_tag.options, "start", 0), option_int(in_tag.options, "length", 10));
	open_block(in_tag, "fade");
}

void RichTextLabel::BBCodeParser::handle_shake(const Tag &in_tag) {
	using namespace rich_text_bbcode;
	const OptionMap &options = in_tag.options;
	label.push_shake(option_int(options, "level", 5), option_float(options, "rate", 20.0f), option_int(options, "connected", 1) != 0);
	open_block(in_tag, "shake");
	label.set_internal_frame_enabled(true);
}

void RichTextLabel::BBCodeParser::handle_wave(const Tag &in_tag) {
	using namespace rich_text_bbcode;
	const OptionMap &options = in_tag.options;
	label.push_wave(option_float(options, "freq", 5.0f), option_float(options, "amp", 20.0f), option_int(options, "connected", 1) != 0);
	open_block(in_tag, "wave");
	label.set_internal_frame_enabled(true);
}

void RichTextLabel::BBCodeParser::handle_tornado(const Tag &in_tag) {
	using namespace rich_text_bbcode;
	const OptionMap &options = in_tag.options;
	label.push_tornado(option_float(options, "freq", 1.0f), option_float(options, "radius", 10.0f), option_int(options, "connected", 1) != 0);
	open_block(in_tag, "tornado");
	label.set_internal_frame_enabled(true);
}

void RichTextLabel::BBCodeParser::handle_rainbow(const Tag &in_tag) {
	using namespace rich_text_bbcode;
	const OptionMap &options = in_tag.options;
	label.push_rainbow(option_float(options, "sat", 0.8f), option_float(options, "val", 0.8f), option_float(options, "freq", 1.0f), option_float(options, "speed", 1.0f));
	open_block(in_tag, "rainbow");
	label.set_internal_frame_enabled(true);
}

void RichTextLabel::BBCodeParser::handle_pulse(const Tag &in_tag) {
	using namespace rich_text_bbcode;
	const OptionMap &options = in_tag.options;
	label.push_pulse(option_color(options, "color", Color(1, 1, 1, 0.25)), option_float(options, "freq", 1.0f), option_float(options, "ease", -2.0f));
	open_block(in_tag, "pulse");
	label.set_internal_frame_enabled(true);
}

void RichTextLabel::parse_bbcode(const String &in_bbcode) {
	clear();
	append_text(in_bbcode);
}

void RichTextLabel::append_text(const String &in_bbcode) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	parsing_bbcode.store(true);
	BBCodeParser(*this, in_bbcode.replace("\r\n", "\n")).run();
	parsing_bbcode.store(false);
}

void RichTextLabel::_normalize_subtags(Vector<String> &subtags) {
	for (String &subtag : subtags) {
		subtag = subtag.unquote();
	}
}

String RichTextLabel::_get_tag_value(const String &in_tag) {
	return in_tag.substr(in_tag.find_char('=') + 1);
}

int RichTextLabel::_find_unquoted(const String &in_src, char32_t in_chr, int in_from) {
	if (in_from < 0) {
		return -1;
	}

	const char32_t *src = in_src.get_data();
	const int length = in_src.length();
	char32_t closing_quote = 0; // Zero outside quotes.
	for (int i = in_from; i < length; i++) {
		if (closing_quote != 0) {
			if (src[i] == closing_quote) {
				closing_quote = 0;
			}
		} else if (src[i] == '"' || src[i] == '\'') {
			closing_quote = src[i];
		} else if (src[i] == in_chr) {
			return i;
		}
	}
	return -1;
}

Vector<String> RichTextLabel::_split_unquoted(const String &in_src, char32_t in_splitter) {
	Vector<String> pieces;
	const int length = in_src.length();
	int from = 0;
	while (from < length) {
		int end = _find_unquoted(in_src, in_splitter, from);
		if (end < 0) {
			end = length;
		}
		if (end > from) {
			pieces.push_back(in_src.substr(from, end - from));
		}
		from = end + 1;
	}
	return pieces;
}
