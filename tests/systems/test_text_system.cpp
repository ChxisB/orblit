/**************************************************************************/
/*  test_text_system.cpp                                                  */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_text_system)

#ifdef TOOLS_ENABLED

#include "core/io/file_access.h"
#include "core/variant/typed_array.h"
#include "editor/import/resource_importer_dynamic_font.h"
#include "editor/themes/builtin_fonts.gen.h"
#include "systems/text/text_system.h"
#include "tests/test_utils.h"

namespace TestTextSystem {

constexpr int FONT_SIZE = 16;

struct FontFace {
	const uint8_t *bytes;
	int64_t size;
};

constexpr FontFace INTER = { _font_Inter_Regular, _font_Inter_Regular_size };
constexpr FontFace NOTO_SANS_THAI = { _font_NotoSansThai_Regular, _font_NotoSansThai_Regular_size };
constexpr FontFace VAZIRMATN = { _font_Vazirmatn_Regular, _font_Vazirmatn_Regular_size };

using LineBreakFlags = BitField<TextSystem::LineBreakFlag>;
using JustificationFlags = BitField<TextSystem::JustificationFlag>;

const LineBreakFlags WRAP = TextSystem::BREAK_MANDATORY | TextSystem::BREAK_WORD_BOUND;
const LineBreakFlags WRAP_TRIM_START = WRAP.get_combined(TextSystem::BREAK_TRIM_START_EDGE_SPACES);
const LineBreakFlags WRAP_TRIM_END = WRAP.get_combined(TextSystem::BREAK_TRIM_END_EDGE_SPACES);
const LineBreakFlags WRAP_TRIM_BOTH = WRAP_TRIM_START.get_combined(TextSystem::BREAK_TRIM_END_EDGE_SPACES);

const JustificationFlags SPACES_ONLY = TextSystem::JUSTIFICATION_WORD_BOUND;
const JustificationFlags SPACES_AND_KASHIDA = SPACES_ONLY.get_combined(TextSystem::JUSTIFICATION_KASHIDA);

// The flags that tell where a line may or must end, and where a run was stretched.
constexpr uint16_t LAYOUT_FLAGS = TextSystem::GRAPHEME_IS_BREAK_HARD | TextSystem::GRAPHEME_IS_BREAK_SOFT | TextSystem::GRAPHEME_IS_SPACE | TextSystem::GRAPHEME_IS_VIRTUAL | TextSystem::GRAPHEME_IS_ELONGATION;

constexpr uint16_t SOFT_BREAK_SPACE = TextSystem::GRAPHEME_IS_BREAK_SOFT | TextSystem::GRAPHEME_IS_SPACE;
constexpr uint16_t HARD_BREAK_SPACE = TextSystem::GRAPHEME_IS_BREAK_HARD | TextSystem::GRAPHEME_IS_SPACE;
constexpr uint16_t VIRTUAL_SOFT_BREAK_SPACE = SOFT_BREAK_SPACE | TextSystem::GRAPHEME_IS_VIRTUAL;
constexpr uint16_t WRITTEN_ELONGATION = TextSystem::GRAPHEME_IS_ELONGATION;
constexpr uint16_t ADDED_ELONGATION = TextSystem::GRAPHEME_IS_ELONGATION | TextSystem::GRAPHEME_IS_VIRTUAL;

// Every interface that has all of the features. Dummy interfaces have none of them and drop out.
Vector<Ref<TextSystem>> interfaces_with(std::initializer_list<TextSystem::Feature> in_required) {
	Vector<Ref<TextSystem>> found;
	TextSystemManager *manager = TextSystemManager::get_singleton();
	for (int i = 0; i < manager->get_interface_count(); i++) {
		Ref<TextSystem> system = manager->get_interface(i);
		CHECK_MESSAGE(system.is_valid(), "Invalid TS interface.");
		if (system.is_null()) {
			continue;
		}
		bool has_all = true;
		for (const TextSystem::Feature feature : in_required) {
			has_all = has_all && system->has_feature(feature);
		}
		if (has_all) {
			found.push_back(system);
		}
	}
	return found;
}

// Interfaces that can load fonts and lay out simple text.
Vector<Ref<TextSystem>> shaping_interfaces() {
	return interfaces_with({ TextSystem::FEATURE_FONT_DYNAMIC, TextSystem::FEATURE_SIMPLE_LAYOUT });
}

enum class SystemFallback {
	ALLOWED,
	FORBIDDEN,
};

// The fonts of one test on one interface, freed with the object. A copy would free the fonts
// twice and nothing needs to move them, so the copy and move operations are deleted.
struct FontStack {
	Ref<TextSystem> system;
	Array fonts;

	FontStack(const Ref<TextSystem> &in_system, std::initializer_list<FontFace> in_faces, SystemFallback in_fallback = SystemFallback::ALLOWED) :
			system(in_system) {
		for (const FontFace &face : in_faces) {
			const RID font = system->create_font();
			system->font_set_data_ptr(font, face.bytes, face.size);
			if (in_fallback == SystemFallback::FORBIDDEN) {
				system->font_set_allow_system_fallback(font, false);
			}
			fonts.push_back(font);
		}
	}

	~FontStack() {
		for (int i = 0; i < fonts.size(); i++) {
			system->free_rid(fonts[i]);
		}
	}

	FontStack(const FontStack &) = delete;
	FontStack &operator=(const FontStack &) = delete;
	FontStack(FontStack &&) = delete;
	FontStack &operator=(FontStack &&) = delete;
};

// A shaped text buffer, freed with the object. It is deleted for copy and move for the same
// reason as the font stack.
struct ShapedText {
	const FontStack &fonts;
	const RID rid;

	explicit ShapedText(const FontStack &in_fonts) :
			fonts(in_fonts), rid(in_fonts.system->create_shaped_text()) {
		CHECK_MESSAGE(rid != RID(), "Creating text buffer failed.");
	}

	ShapedText(const FontStack &in_fonts, const String &in_text) :
			ShapedText(in_fonts) {
		append(in_text);
	}

	~ShapedText() {
		fonts.system->free_rid(rid);
	}

	ShapedText(const ShapedText &) = delete;
	ShapedText &operator=(const ShapedText &) = delete;
	ShapedText(ShapedText &&) = delete;
	ShapedText &operator=(ShapedText &&) = delete;

	void append(const String &in_text) const {
		const bool added = fonts.system->shaped_text_add_string(rid, in_text, fonts.fonts, FONT_SIZE);
		CHECK_MESSAGE(added, "Adding text to the buffer failed.");
	}

	[[nodiscard]] const Glyph *glyphs() const { return fonts.system->shaped_text_get_glyphs(rid); }
	[[nodiscard]] int glyph_count() const { return fonts.system->shaped_text_get_glyph_count(rid); }
};

struct FontSpan {
	int first_start;
	int last_start;
	int font_slot; // Index into the font stack, or -1 when no font has the glyphs.
};

const FontSpan *span_containing(const FontSpan *in_spans, int in_count, int in_start) {
	for (int i = 0; i < in_count; i++) {
		if (in_start >= in_spans[i].first_start && in_start <= in_spans[i].last_start) {
			return &in_spans[i];
		}
	}
	return nullptr;
}

struct DirectionSpan {
	int first_start;
	int last_start;
	bool right_to_left;
};

struct CharacterBreakCase {
	String first_run;
	String second_run;
	PackedInt32Array substring_breaks; // For the substring that starts at 1 and is 5 long.
	PackedInt32Array full_breaks;
};

// The breaks of a text made from two runs must agree between the buffer, its substring and a plain string.
void check_character_breaks(const FontStack &in_fonts, const CharacterBreakCase &in_case) {
	TextSystem *ts = in_fonts.system.ptr();
	ShapedText text(in_fonts, in_case.first_run);
	text.append(in_case.second_run);

	const RID substring = ts->shaped_text_substr(text.rid, 1, 5);
	CHECK_MESSAGE(substring != RID(), "Creating substring text buffer failed.");
	CHECK_MESSAGE(ts->shaped_text_get_character_breaks(substring) == in_case.substring_breaks, "Invalid substring char breaks.");
	CHECK_MESSAGE(ts->shaped_text_get_character_breaks(text.rid) == in_case.full_breaks, "Invalid char breaks.");
	CHECK_MESSAGE(ts->string_get_character_breaks(in_case.first_run + in_case.second_run) == in_case.full_breaks, "Invalid char breaks of the plain string.");
	ts->free_rid(substring);
}

struct FlaggedGlyph {
	int index;
	uint16_t flags;
};

struct FlagExpectation {
	int glyph_count;
	Vector<FlaggedGlyph> flagged; // Every other glyph has none of the layout flags.
};

void check_layout_flags(const ShapedText &in_text, const FlagExpectation &in_expected) {
	const Glyph *glyphs = in_text.glyphs();
	const int count = in_text.glyph_count();
	CHECK_MESSAGE(count == in_expected.glyph_count, "Invalid glyph count.");
	for (int i = 0; i < count; i++) {
		uint16_t expected = 0;
		for (const FlaggedGlyph &flagged : in_expected.flagged) {
			if (flagged.index == i) {
				expected = flagged.flags;
			}
		}
		CHECK_MESSAGE((glyphs[i].flags & LAYOUT_FLAGS) == expected, vformat("Invalid flags on glyph %d.", i));
	}
}

// Breaks and justification points are marked in two passes, so the flags are read after both.
void check_flags_after_marking(const FontStack &in_fonts, const String &in_text, const FlagExpectation &in_expected) {
	TextSystem *ts = in_fonts.system.ptr();
	ShapedText text(in_fonts, in_text);
	ts->shaped_text_update_breaks(text.rid);
	ts->shaped_text_update_justification_ops(text.rid);
	check_layout_flags(text, in_expected);
}

struct KashidaCase {
	const char *name;
	String text;
	FlagExpectation before_justification_marks;
	FlagExpectation after_justification_marks;
};

void check_kashida_flags(const FontStack &in_fonts, const KashidaCase &in_case) {
	TextSystem *ts = in_fonts.system.ptr();
	ShapedText text(in_fonts, in_case.text);
	ts->shaped_text_update_breaks(text.rid);
	INFO(in_case.name);
	check_layout_flags(text, in_case.before_justification_marks);

	if (ts->has_feature(TextSystem::FEATURE_KASHIDA_JUSTIFICATION)) {
		ts->shaped_text_update_justification_ops(text.rid);
		check_layout_flags(text, in_case.after_justification_marks);
	}
}

struct LineBreakCase {
	const char *name;
	String text;
	float width;
	LineBreakFlags flags;
	PackedInt32Array breaks;
};

void check_line_breaks(const FontStack &in_fonts, const LineBreakCase &in_case) {
	ShapedText text(in_fonts, in_case.text);
	CHECK_MESSAGE(in_fonts.system->shaped_text_get_line_breaks(text.rid, in_case.width, 0, in_case.flags) == in_case.breaks, in_case.name);
}

// The call that takes a list of widths gives the same breaks as the call that takes one width,
// when every line has that width.
void check_line_breaks_with_width_list(const FontStack &in_fonts, const LineBreakCase &in_case) {
	ShapedText text(in_fonts, in_case.text);
	CHECK_MESSAGE(in_fonts.system->shaped_text_get_line_breaks_adv(text.rid, { in_case.width }, 0, false, in_case.flags) == in_case.breaks, in_case.name);
}

constexpr double JUSTIFIED_WIDTH = 100.0;

struct StretchCase {
	const char *name;
	String text;
	JustificationFlags flags;
	bool widens;
};

void check_stretch(const FontStack &in_fonts, const StretchCase &in_case) {
	ShapedText text(in_fonts, in_case.text);
	const double natural = in_fonts.system->shaped_text_get_width(text.rid);
	const double fitted = in_fonts.system->shaped_text_fit_to_width(text.rid, JUSTIFIED_WIDTH, in_case.flags);
	if (in_case.widens) {
		CHECK_MESSAGE((fitted > natural && fitted <= JUSTIFIED_WIDTH), in_case.name);
	} else {
		CHECK_MESSAGE(fitted == doctest::Approx(natural), in_case.name);
	}
}

// The index of the first character that is not a letter, or -1 when all are letters.
int first_non_letter(const Ref<TextSystem> &in_system, const String &in_text) {
	for (int i = 0; i < in_text.length(); i++) {
		if (!in_system->is_valid_letter(in_text[i])) {
			return i;
		}
	}
	return -1;
}

struct LetterCase {
	const char32_t *text;
	int expected_index;
};

// Text that must not be taken for a name.
const char32_t *const NOT_IDENTIFIERS[] = {
	U"-30", U"100", U"10.1", U"10,1", U"1e2", U"1e-2", U"1e2e3", U"0xAB", U"1Test", U"Test*1", U"test_tes teT"
};

// Names in several scripts, with and without digits or underscores.
const char32_t *const IDENTIFIERS[] = {
	U"AB",
	U"Test1",
	U"test_testeT",
	U"عَلَيْكُمْ",
	U"عَلَيْكُمْTest",
	U"ӒӖӚӜ",
	U"_test",
	U"ÂÃÄÅĀĂĄÇĆĈĊ"
};

struct BaseLetter {
	char32_t base;
	const char32_t *forms;
};

// Each row lists the letters that strip_diacritics must reduce to the base letter.
const BaseLetter ACCENTED_FORMS[] = {
	{ U'Α', U"Ά" },
	{ U'Ε', U"Έ" },
	{ U'Η', U"Ή" },
	{ U'Ι', U"ΊΪ" },
	{ U'Ο', U"Ό" },
	{ U'Υ', U"ΎΫϓϔ" },
	{ U'Ω', U"Ώ" },
	{ U'α', U"ά" },
	{ U'ε', U"έ" },
	{ U'η', U"ή" },
	{ U'ι', U"ίΐϊ" },
	{ U'υ', U"ΰϋύ" },
	{ U'ο', U"ό" },
	{ U'ω', U"ώ" },
	{ U'Е', U"ЀЁӖ" },
	{ U'Г', U"Ѓ" },
	{ U'І', U"Ї" },
	{ U'К', U"Ќ" },
	{ U'И', U"ЍӢӤЙ" },
	{ U'У', U"ЎӮӰӲ" },
	{ U'А', U"ӐӒ" },
	{ U'Ә', U"Ӛ" },
	{ U'Ж', U"Ӝ" },
	{ U'З', U"Ӟ" },
	{ U'О', U"Ӧ" },
	{ U'Ө', U"Ӫ" },
	{ U'Э', U"Ӭ" },
	{ U'Ч', U"Ӵ" },
	{ U'Ы', U"Ӹ" },
	{ U'е', U"ѐёӗ" },
	{ U'г', U"ѓ" },
	{ U'і', U"ї" },
	{ U'к', U"ќ" },
	{ U'и', U"ѝӣӥй" },
	{ U'у', U"ўӯӱӳ" },
	{ U'а', U"ӑӓ" },
	{ U'ә', U"ӛ" },
	{ U'ж', U"ӝ" },
	{ U'з', U"ӟ" },
	{ U'о', U"ӧ" },
	{ U'ө', U"ӫ" },
	{ U'э', U"ӭ" },
	{ U'ч', U"ӵ" },
	{ U'ы', U"ӹ" },
	{ U'A', U"ÀÁÂÃÄÅĀĂĄǍǞǠǺȀȂȦḀ" },
	{ U'C', U"ÇĆĈĊČḈ" },
	{ U'D', U"ĎḊḌḎḐḒ" },
	{ U'E', U"ÈÉÊËĒĔĖĘĚȆȨḔḖḘḚḜ" },
	{ U'G', U"ĜĞĠĢǦǴḠ" },
	{ U'H', U"ĤȞḢḤḦḨḪ" },
	{ U'I', U"ÌÍÎÏĨĪĬĮİǏȈḬḮ" },
	{ U'J', U"Ĵ" },
	{ U'K', U"ĶǨḰḲḴ" },
	{ U'L', U"ĹĻĽḶḸḺḼ" },
	{ U'N', U"ÑŃŅŇǸṄṆṈṊ" },
	{ U'O', U"ÒÓÔÕÖŌŎŐƠǑǪǬȌȎȪȬȮȰṌṎṐṒ" },
	{ U'R', U"ŔŖŘȐȒṘṚṜṞ" },
	{ U'S', U"ŚŜŞŠȘṠṢṤṦṨ" },
	{ U'T', U"ŢŤȚṪṬṮṰ" },
	{ U'U', U"ÙÚÛÜŨŪŬŮŰŲƯǓǕǗǙǛȔȖṲṴṶṸṺ" },
	{ U'W', U"ŴẀẂẄẆẈ" },
	{ U'Y', U"ÝŶẎ" },
	{ U'Z', U"ŹŻŽẐẒẔ" },
	{ U'a', U"àáâãäåāăąǎǟǡǻȁȃȧḁ" },
	{ U'c', U"çćĉċčḉ" },
	{ U'd', U"ďḋḍḏḑḓ" },
	{ U'e', U"èéêëēĕėęěȇȩ" },
	{ U'g', U"ĝğġģǧǵḡ" },
	{ U'h', U"ĥȟẖ" },
	{ U'i', U"ìíîïĩīĭįǐȉȋḭḯ" },
	{ U'j', U"ĵ" },
	{ U'k', U"ķǩḱḳḵ" },
	{ U'l', U"ĺļľḷḹḻḽ" },
	{ U'n', U"ñńņňǹṅṇṉṋ" },
	{ U'o', U"òóôõöōŏőơǒǫǭȍȏȫȭȯȱṍṏṑṓ" },
	{ U'r', U"ŕŗřȑȓṙṛṝṟ" },
	{ U's', U"śŝşšșṡṣṥṧṩẛ" },
	{ U't', U"ţťțṫṭṯṱẗ" },
	{ U'u', U"ùúûüũūŭůűųưǔǖǘǚǜȕȗṳṵṷṹṻ" },
	{ U'w', U"ŵẁẃẅẇẉẘ" },
	{ U'y', U"ýÿŷẏẙ" },
	{ U'z', U"źżžẑẓẕ" },
	{ U'Æ', U"ǢǼ" },
	{ U'B', U"ḂḄḆ" },
	{ U'F', U"Ḟ" },
	{ U'M', U"ḾṀṂ" },
	{ U'P', U"ṔṖ" },
	{ U'æ', U"ǣǽ" },
	{ U'b', U"ḃḅḇ" },
	{ U'f', U"ḟ" },
	{ U'm', U"ḿṁṃ" },
	{ U'p', U"ṗṕ" },
	{ U'V', U"ṼṾ" },
	{ U'X', U"ẊẌ" },
	{ U'v', U"ṽṿ" },
	{ U'x', U"ẋẍ" },
};

// Letters that look accented but are letters of their own, so they stay as they are.
const char32_t *const SEPARATE_LETTERS = U"ŊØŋø";

TEST_SUITE("[TextSystem]") {
	TEST_CASE("[TextSystem] Font data loads and maps characters to glyphs") {
		for (const Ref<TextSystem> &ts : interfaces_with({ TextSystem::FEATURE_FONT_DYNAMIC })) {
			INFO("Interface: ", ts->get_name());
			const RID font = ts->create_font();
			ts->font_set_data_ptr(font, INTER.bytes, INTER.size);
			CHECK_MESSAGE(font != RID(), "Loading font failed.");
			const int64_t glyph_a = ts->font_get_glyph_index(font, FONT_SIZE, 'A', 0);
			CHECK(glyph_a != 0);
			CHECK(glyph_a != ts->font_get_glyph_index(font, FONT_SIZE, 'B', 0));
			ts->free_rid(font);
		}
	}

	TEST_CASE("[TextSystem] A glyph comes from the first font that has its character") {
		// The offsets are start positions of glyphs in the text below. Glyph 6, the space
		// after the Thai word, is not checked.
		const FontSpan spans[] = {
			{ 0, 5, 1 }, // The Thai word.
			{ 7, 15, 0 }, // The two Latin words.
			{ 16, 18, -1 }, // The Hebrew word, which none of the fonts cover.
		};
		const String text = U"คนอ้วน khon uan ראה";
		for (const Ref<TextSystem> &ts : shaping_interfaces()) {
			INFO("Interface: ", ts->get_name());
			FontStack fonts(ts, { INTER, NOTO_SANS_THAI }, SystemFallback::FORBIDDEN);
			ShapedText shaped(fonts, text);
			const Glyph *glyphs = shaped.glyphs();
			CHECK_MESSAGE(shaped.glyph_count() != 0, "Shaping failed");
			for (int i = 0; i < shaped.glyph_count(); i++) {
				const Glyph &glyph = glyphs[i];
				const FontSpan *span = span_containing(spans, std_size(spans), glyph.start);
				if (span != nullptr) {
					const RID expected_font = span->font_slot < 0 ? RID() : RID(fonts.fonts[span->font_slot]);
					CHECK_MESSAGE(glyph.font_rid == expected_font, "Incorrect font selected.");
				}
				if (glyph.start >= 17) {
					CHECK_MESSAGE(glyph.index == int64_t(text[glyph.start]), "Incorrect glyph index.");
				}
				CHECK_MESSAGE((glyph.start >= 0 && glyph.end <= text.length()), "Incorrect glyph range.");
				CHECK_MESSAGE(glyph.font_size == FONT_SIZE, "Incorrect glyph font size.");
			}
		}
	}

	TEST_CASE("[TextSystem] Arabic runs are right to left inside a left to right sentence") {
		const DirectionSpan spans[] = {
			{ 0, 6, false }, // "Arabic" and the space after it.
			{ 9, 22, true }, // The Arabic word.
			{ 27, 1000, false }, // The transliteration, to the end of the text.
		};
		const String text = U"Arabic (اَلْعَرَبِيَّةُ, al-ʿarabiyyah)";
		for (const Ref<TextSystem> &ts : interfaces_with({ TextSystem::FEATURE_FONT_DYNAMIC, TextSystem::FEATURE_BIDI_LAYOUT })) {
			INFO("Interface: ", ts->get_name());
			FontStack fonts(ts, { INTER, VAZIRMATN });
			ShapedText shaped(fonts, text);
			const Glyph *glyphs = shaped.glyphs();
			CHECK_MESSAGE(shaped.glyph_count() != 0, "Shaping failed");
			for (int i = 0; i < shaped.glyph_count(); i++) {
				if (glyphs[i].count == 0) {
					continue; // Only the first glyph of a grapheme carries its flags.
				}
				for (const DirectionSpan &span : spans) {
					if (glyphs[i].start >= span.first_start && glyphs[i].start <= span.last_start) {
						const bool right_to_left = (glyphs[i].flags & TextSystem::GRAPHEME_IS_RTL) != 0;
						CHECK_MESSAGE(right_to_left == span.right_to_left, "Incorrect direction.");
					}
				}
			}
		}
	}

	TEST_CASE("[TextSystem] Character breaks follow the characters of a text") {
		const CharacterBreakCase breaks = { "Xtest", "xs", { 2, 3, 4, 5, 6 }, { 1, 2, 3, 4, 5, 6, 7 } };
		for (const Ref<TextSystem> &ts : shaping_interfaces()) {
			INFO("Interface: ", ts->get_name());
			FontStack fonts(ts, { INTER, NOTO_SANS_THAI, VAZIRMATN }, SystemFallback::FORBIDDEN);
			check_character_breaks(fonts, breaks);
		}
	}

	TEST_CASE("[TextSystem] An emoji sequence is one character") {
		// A heart, a variation selector, a joiner and a flame make one emoji of four code points.
		const CharacterBreakCase breaks = { U"X❤️‍\U0001F525", "xs", { 5, 6 }, { 1, 5, 6, 7 } };
		const Vector<Ref<TextSystem>> systems = interfaces_with({ TextSystem::FEATURE_FONT_DYNAMIC, TextSystem::FEATURE_SIMPLE_LAYOUT, TextSystem::FEATURE_BREAK_ITERATORS });
		for (const Ref<TextSystem> &ts : systems) {
			INFO("Interface: ", ts->get_name());
			FontStack fonts(ts, { INTER, NOTO_SANS_THAI, VAZIRMATN }, SystemFallback::FORBIDDEN);
			check_character_breaks(fonts, breaks);
		}
	}

	TEST_CASE("[TextSystem] Characters after an emoji in another language keep their positions") {
		const Vector<Ref<TextSystem>> systems = interfaces_with({ TextSystem::FEATURE_FONT_DYNAMIC, TextSystem::FEATURE_SIMPLE_LAYOUT, TextSystem::FEATURE_BREAK_ITERATORS });
		for (const Ref<TextSystem> &ts : systems) {
			INFO("Interface: ", ts->get_name());
			FontStack fonts(ts, { INTER }, SystemFallback::FORBIDDEN);
			const RID shaped = ts->create_shaped_text();
			// ICU counts each emoji as two units.
			ts->shaped_text_add_string(shaped, U"\U0001F600\U0001F600 ", fonts.fonts, FONT_SIZE, Dictionary(), "en");
			ts->shaped_text_add_string(shaped, "abc", fonts.fonts, FONT_SIZE, Dictionary(), "fr");

			CHECK(ts->shaped_text_get_character_breaks(shaped) == PackedInt32Array({ 1, 2, 3, 4, 5, 6 }));
			ts->free_rid(shaped);
		}
	}

	TEST_CASE("[TextSystem] Spaces and a newline mark where lines may end") {
		const FlagExpectation expected = {
			30,
			{ { 4, SOFT_BREAK_SPACE }, { 9, SOFT_BREAK_SPACE }, { 14, SOFT_BREAK_SPACE }, { 19, SOFT_BREAK_SPACE }, { 24, SOFT_BREAK_SPACE }, { 29, HARD_BREAK_SPACE } }
		};
		for (const Ref<TextSystem> &ts : shaping_interfaces()) {
			INFO("Interface: ", ts->get_name());
			FontStack fonts(ts, { INTER, NOTO_SANS_THAI, VAZIRMATN }, SystemFallback::FORBIDDEN);
			check_flags_after_marking(fonts, "Test test long text long text\n", expected);
		}
	}

	TEST_CASE("[TextSystem] Thai words are separated by marked spaces") {
		const FlagExpectation expected = { 25, { { 4, SOFT_BREAK_SPACE }, { 9, SOFT_BREAK_SPACE }, { 16, SOFT_BREAK_SPACE }, { 20, SOFT_BREAK_SPACE } } };
		for (const Ref<TextSystem> &ts : shaping_interfaces()) {
			INFO("Interface: ", ts->get_name());
			FontStack fonts(ts, { INTER, NOTO_SANS_THAI, VAZIRMATN }, SystemFallback::FORBIDDEN);
			check_flags_after_marking(fonts, U"เป็น ภาษา ราชการ และ ภาษา", expected);
		}
	}

	TEST_CASE("[TextSystem] Thai text without spaces gets virtual spaces between words") {
		const FlagExpectation expected = {
			25,
			{ { 4, VIRTUAL_SOFT_BREAK_SPACE }, { 9, VIRTUAL_SOFT_BREAK_SPACE }, { 16, VIRTUAL_SOFT_BREAK_SPACE }, { 20, VIRTUAL_SOFT_BREAK_SPACE } }
		};
		const Vector<Ref<TextSystem>> systems = interfaces_with({ TextSystem::FEATURE_FONT_DYNAMIC, TextSystem::FEATURE_SIMPLE_LAYOUT, TextSystem::FEATURE_BREAK_ITERATORS });
		for (const Ref<TextSystem> &ts : systems) {
			INFO("Interface: ", ts->get_name());
			FontStack fonts(ts, { INTER, NOTO_SANS_THAI, VAZIRMATN }, SystemFallback::FORBIDDEN);
			check_flags_after_marking(fonts, U"เป็นภาษาราชการและภาษา", expected);
		}
	}

	TEST_CASE("[TextSystem] Arabic text gets stretch points when the interface can stretch") {
		const KashidaCase cases[] = {
			{ "A tatweel in the text", U"الحمـد", { 6, {} }, { 6, { { 1, WRITTEN_ELONGATION } } } },
			{ "A word without a tatweel", U"الحمد", { 5, {} }, { 6, { { 1, ADDED_ELONGATION } } } },
			{ "A sentence of three words",
					U"الحمـد الرياضي العربي",
					{ 21, { { 6, SOFT_BREAK_SPACE }, { 14, SOFT_BREAK_SPACE } } },
					{ 23, { { 3, ADDED_ELONGATION }, { 7, SOFT_BREAK_SPACE }, { 9, ADDED_ELONGATION }, { 16, SOFT_BREAK_SPACE }, { 18, WRITTEN_ELONGATION } } } },
		};
		for (const Ref<TextSystem> &ts : shaping_interfaces()) {
			INFO("Interface: ", ts->get_name());
			FontStack fonts(ts, { INTER, NOTO_SANS_THAI, VAZIRMATN }, SystemFallback::FORBIDDEN);
			for (const KashidaCase &kashida_case : cases) {
				check_kashida_flags(fonts, kashida_case);
			}
		}
	}

	TEST_CASE("[TextSystem] Lines wrap at the spaces and the line feeds of a text") {
		const LineBreakCase cases[] = {
			{ "Thai phrase after 12 spaces", U"            เมาส์ตัวนี้", 90.0f, WRAP, { 0, 17, 17, 23 } },
			{ "Thai phrase after 14 spaces", U"              กู้ไฟล์", 90.0f, WRAP, { 0, 17, 17, 21 } },
			{ "Short Thai phrase after 13 spaces", U"             ไม่มีคำ", 90.0f, WRAP, { 0, 18, 18, 20 } },
			{ "Longer Thai phrase after 13 spaces", U"             ไม่มีคำพูด", 90.0f, WRAP, { 0, 18, 18, 23 } },
			{ "Short Thai phrase after 12 spaces", U"            ไม่มีคำ", 90.0f, WRAP, { 0, 17, 17, 19 } },
			{ "Thai phrase and a line feed after 9 spaces", U"         มีอุปกรณ์\nนี้", 90.0f, WRAP, { 0, 11, 11, 19, 19, 22 } },
			{ "Arabic words with a stretched last word", U"الحمدا لحمدا لحمـــد", 90.0f, WRAP, { 0, 13, 13, 20 } },
			{ "Arabic word and a Latin word after 9 spaces", U"         الحمد test", 90.0f, WRAP, { 0, 15, 15, 19 } },
			{ "Arabic sentence of three words", U"الحمـد الرياضي العربي", 90.0f, WRAP, { 0, 7, 7, 15, 15, 21 } },
			{ "Carriage return after a space", U"test \rtest", 90.0f, WRAP, { 0, 6, 6, 10 } },
			{ "Carriage return before a space", U"test\r test", 90.0f, WRAP, { 0, 5, 5, 10 } },
			{ "Carriage returns around a space", U"test\r test \r test", 90.0f, WRAP, { 0, 5, 5, 12, 12, 17 } },
		};
		for (const Ref<TextSystem> &ts : interfaces_with({ TextSystem::FEATURE_FONT_DYNAMIC, TextSystem::FEATURE_SIMPLE_LAYOUT, TextSystem::FEATURE_BREAK_ITERATORS })) {
			INFO("Interface: ", ts->get_name());
			FontStack fonts(ts, { INTER, NOTO_SANS_THAI, VAZIRMATN }, SystemFallback::FORBIDDEN);
			for (const LineBreakCase &line_case : cases) {
				check_line_breaks(fonts, line_case);
				check_line_breaks_with_width_list(fonts, line_case);
			}
		}
	}

	TEST_CASE("[TextSystem] Line breaks default to mandatory and word breaks") {
		for (const Ref<TextSystem> &ts : interfaces_with({ TextSystem::FEATURE_FONT_DYNAMIC, TextSystem::FEATURE_SIMPLE_LAYOUT, TextSystem::FEATURE_BREAK_ITERATORS })) {
			INFO("Interface: ", ts->get_name());
			FontStack fonts(ts, { INTER, NOTO_SANS_THAI, VAZIRMATN }, SystemFallback::FORBIDDEN);
			for (const String &line : { String("test\r test \r test"), String("test \rtest") }) {
				ShapedText text(fonts, line);
				CHECK(ts->shaped_text_get_line_breaks(text.rid, 90.0) == ts->shaped_text_get_line_breaks(text.rid, 90.0, 0, WRAP));
				CHECK(ts->shaped_text_get_line_breaks_adv(text.rid, { 90.0 }) == ts->shaped_text_get_line_breaks_adv(text.rid, { 90.0 }, 0, true, WRAP));
			}
		}
	}

	TEST_CASE("[TextSystem] Spaces at the edges of a line are trimmed on request") {
		const LineBreakCase cases[] = {
			{ "Space before a carriage return, both edges trimmed", U"test \rtest", 90.0f, WRAP_TRIM_BOTH, { 0, 4, 6, 10 } },
			{ "Space before a carriage return, start trimmed", U"test \rtest", 90.0f, WRAP_TRIM_START, { 0, 6, 6, 10 } },
			{ "Space after a carriage return, both edges trimmed", U"test\r test", 90.0f, WRAP_TRIM_BOTH, { 0, 4, 6, 10 } },
			{ "Space after a carriage return, end trimmed", U"test\r test", 90.0f, WRAP_TRIM_END, { 0, 4, 5, 10 } },
			{ "Spaces around carriage returns, both edges trimmed", U"test\r test \r test", 90.0f, WRAP_TRIM_BOTH, { 0, 4, 6, 10, 13, 17 } },
			{ "Spaces around carriage returns, start trimmed", U"test\r test \r test", 90.0f, WRAP_TRIM_START, { 0, 5, 6, 12, 13, 17 } },
			{ "Spaces around carriage returns, end trimmed", U"test\r test \r test", 90.0f, WRAP_TRIM_END, { 0, 4, 5, 10, 12, 17 } },
		};
		for (const Ref<TextSystem> &ts : interfaces_with({ TextSystem::FEATURE_FONT_DYNAMIC, TextSystem::FEATURE_SIMPLE_LAYOUT, TextSystem::FEATURE_BREAK_ITERATORS })) {
			INFO("Interface: ", ts->get_name());
			FontStack fonts(ts, { INTER, NOTO_SANS_THAI, VAZIRMATN }, SystemFallback::FORBIDDEN);
			for (const LineBreakCase &line_case : cases) {
				check_line_breaks(fonts, line_case);
				check_line_breaks_with_width_list(fonts, line_case);
			}
		}
	}

	TEST_CASE("[TextSystem] Trimmed lines stay inside the text") {
		// A mark on a space makes a cluster of several glyphs, and a narrow cut
		// trims right at the end of the glyphs.
		const String texts[] = { U"test test \u0301", U"a \u0301 b \u0301", U"test \u0301\u0301", U"a \u0301", U"aa bb  \u0301\u0302", U"เมาส์ตัว \u0301 " };
		const LineBreakFlags trim_both = WRAP_TRIM_BOTH.get_combined(TextSystem::BREAK_GRAPHEME_BOUND);
		for (const Ref<TextSystem> &ts : interfaces_with({ TextSystem::FEATURE_FONT_DYNAMIC, TextSystem::FEATURE_SIMPLE_LAYOUT })) {
			INFO("Interface: ", ts->get_name());
			FontStack fonts(ts, { INTER, NOTO_SANS_THAI }, SystemFallback::FORBIDDEN);
			for (const String &line : texts) {
				ShapedText text(fonts, line);
				for (int width = 1; width < 120; width += 2) {
					for (const LineBreakFlags &flags : { trim_both, WRAP_TRIM_BOTH, WRAP_TRIM_START, WRAP_TRIM_END }) {
						PackedInt32Array positions = ts->shaped_text_get_line_breaks(text.rid, width, 0, flags);
						positions.append_array(ts->shaped_text_get_line_breaks_adv(text.rid, { float(width) }, 0, false, flags));
						for (const int32_t position : positions) {
							CHECK_MESSAGE((position >= 0 && position <= line.length()), "Width ", width, " gave position ", position);
						}
					}
				}
			}
		}
	}

	TEST_CASE("[TextSystem] Each way of cutting off text has its flags") {
		const struct {
			TextSystem::OverrunBehavior behavior;
			int flags;
		} cases[] = {
			{ TextSystem::OVERRUN_NO_TRIMMING, TextSystem::OVERRUN_NO_TRIM },
			{ TextSystem::OVERRUN_TRIM_CHAR, TextSystem::OVERRUN_TRIM },
			{ TextSystem::OVERRUN_TRIM_WORD, TextSystem::OVERRUN_TRIM | TextSystem::OVERRUN_TRIM_WORD_ONLY },
			{ TextSystem::OVERRUN_TRIM_ELLIPSIS, TextSystem::OVERRUN_TRIM | TextSystem::OVERRUN_ADD_ELLIPSIS },
			{ TextSystem::OVERRUN_TRIM_WORD_ELLIPSIS, TextSystem::OVERRUN_TRIM | TextSystem::OVERRUN_TRIM_WORD_ONLY | TextSystem::OVERRUN_ADD_ELLIPSIS },
			{ TextSystem::OVERRUN_TRIM_ELLIPSIS_FORCE, TextSystem::OVERRUN_TRIM | TextSystem::OVERRUN_ADD_ELLIPSIS | TextSystem::OVERRUN_SHORT_STRING_ELLIPSIS },
			{ TextSystem::OVERRUN_TRIM_WORD_ELLIPSIS_FORCE, TextSystem::OVERRUN_TRIM | TextSystem::OVERRUN_TRIM_WORD_ONLY | TextSystem::OVERRUN_ADD_ELLIPSIS | TextSystem::OVERRUN_SHORT_STRING_ELLIPSIS },
		};
		for (const auto &overrun_case : cases) {
			CHECK(int64_t(TextSystem::get_overrun_flags_from_behavior(overrun_case.behavior)) == overrun_case.flags);
		}
	}

	TEST_CASE("[TextSystem] Scripts read the glyphs as dictionaries") {
		for (const Ref<TextSystem> &ts : interfaces_with({ TextSystem::FEATURE_FONT_DYNAMIC, TextSystem::FEATURE_SIMPLE_LAYOUT })) {
			INFO("Interface: ", ts->get_name());
			FontStack fonts(ts, { INTER }, SystemFallback::FORBIDDEN);
			ShapedText text(fonts, "fit");
			const Glyph *glyphs = ts->shaped_text_get_glyphs(text.rid);
			const Array read = ts->call("shaped_text_get_glyphs", text.rid);
			REQUIRE(read.size() == ts->shaped_text_get_glyph_count(text.rid));
			const Dictionary first = read[0];
			CHECK(first.size() == 11);
			CHECK(int(first["end"]) == glyphs[0].end);
			CHECK(int(first["index"]) == glyphs[0].index);
			CHECK(RID(first["font_rid"]) == glyphs[0].font_rid);
			CHECK(Array(ts->call("shaped_text_sort_logical", text.rid)) == read);
			CHECK(Array(ts->call("shaped_text_get_ellipsis_glyphs", text.rid)).is_empty());
		}
	}

	TEST_CASE("[TextSystem] A narrow width wraps a text at each word") {
		const LineBreakFlags adaptive = WRAP.get_combined(TextSystem::BREAK_ADAPTIVE);
		const LineBreakFlags adaptive_trimmed = adaptive.get_combined(TextSystem::BREAK_TRIM_START_EDGE_SPACES).get_combined(TextSystem::BREAK_TRIM_END_EDGE_SPACES);
		const LineBreakCase cases[] = {
			{ "Every word on its own line", "test test test", 1.0f, WRAP, { 0, 5, 5, 10, 10, 14 } },
			{ "Spaces trimmed from the lines", "test test test", 35.0f, WRAP_TRIM_BOTH, { 0, 4, 5, 9, 10, 14 } },
			{ "Two words that do not fit together", "Word Wrap", 43.0f, WRAP, { 0, 5, 5, 9 } },
			{ "Two words, trimmed", "Word Wrap", 43.0f, WRAP_TRIM_BOTH, { 0, 4, 5, 9 } },
			{ "Two words, adaptive and trimmed", "Word Wrap", 43.0f, adaptive_trimmed, { 0, 4, 5, 9 } },
			{ "Two words, adaptive and not trimmed", "Word Wrap", 43.0f, adaptive, { 0, 4, 4, 5, 5, 9 } },
		};
		for (const Ref<TextSystem> &ts : shaping_interfaces()) {
			INFO("Interface: ", ts->get_name());
			FontStack fonts(ts, { INTER, NOTO_SANS_THAI });
			for (const LineBreakCase &line_case : cases) {
				check_line_breaks(fonts, line_case);
			}
		}
	}

	TEST_CASE("[TextSystem] Kashida stretches Arabic words that have no spaces") {
		const StretchCase cases[] = {
			{ "One word, spaces only", U"الحمد", SPACES_ONLY, false },
			{ "One word, with kashida", U"الحمد", SPACES_AND_KASHIDA, true },
			{ "Arabic and Latin words, spaces only", U"الحمد test", SPACES_ONLY, true },
			{ "Arabic and Latin words, with kashida", U"الحمد test", SPACES_AND_KASHIDA, true },
		};
		const Vector<Ref<TextSystem>> systems = interfaces_with({ TextSystem::FEATURE_FONT_DYNAMIC, TextSystem::FEATURE_SIMPLE_LAYOUT, TextSystem::FEATURE_KASHIDA_JUSTIFICATION });
		for (const Ref<TextSystem> &ts : systems) {
			INFO("Interface: ", ts->get_name());
			FontStack fonts(ts, { INTER, VAZIRMATN });
			for (const StretchCase &stretch_case : cases) {
				check_stretch(fonts, stretch_case);
			}
		}
	}

	TEST_CASE("[TextSystem] Justification widens the spaces between words") {
		const StretchCase stretch_case = { "Two Latin words", "test test", SPACES_ONLY, true };
		for (const Ref<TextSystem> &ts : shaping_interfaces()) {
			INFO("Interface: ", ts->get_name());
			FontStack fonts(ts, { INTER, VAZIRMATN });
			check_stretch(fonts, stretch_case);
		}
	}

	TEST_CASE("[TextSystem] Names are told from numbers and punctuation") {
		for (const Ref<TextSystem> &ts : interfaces_with({})) {
			INFO("Interface: ", ts->get_name());
			for (const char32_t *text : NOT_IDENTIFIERS) {
				CHECK_FALSE_MESSAGE(ts->is_valid_identifier(text), String(text));
			}
			for (const char32_t *text : IDENTIFIERS) {
				CHECK_MESSAGE(ts->is_valid_identifier(text), String(text));
			}
		}
	}

	TEST_CASE("[TextSystem] A joiner is allowed inside a name where the script needs one") {
		// Persian, Malayalam and Sinhala names that contain a zero width (non) joiner.
		const char32_t *const names[] = { U"نامه‌ای", U"ദൃക്‌സാക്ഷി", U"ශ්‍රී" };
		for (const Ref<TextSystem> &ts : interfaces_with({ TextSystem::FEATURE_UNICODE_IDENTIFIERS })) {
			INFO("Interface: ", ts->get_name());
			for (const char32_t *name : names) {
				CHECK_MESSAGE(ts->is_valid_identifier(name), String(name));
			}
		}
	}

	TEST_CASE("[TextSystem] The first character that is not a letter is found") {
		const LetterCase cases[] = {
			{ U"-30", 0 },
			{ U"a.1", 1 },
			{ U"a,1", 1 },
			{ U"1e-2", 0 },
			{ U"«", 0 }, // A quotation mark.
			{ U"9lives", 0 },
			{ U"x y", 1 },
			{ U"AB", -1 },
			{ U"Test1", 4 },
			{ U"Te*st", 2 },
			{ U"test_teste", 4 },
			{ U"test test", 4 },
			{ U"Ωα", -1 }, // Greek.
			{ U"كЂܖଅ", -1 }, // Arabic, Cyrillic, Syriac and Oriya.
			{ U"كЂܖଅTestオ両", -1 }, // The same, then Latin and Japanese.
			{ U"ӒӖӚӜ", -1 }, // Cyrillic with marks.
			{ U"ÂÃÄÅĀĂĄÇĆĈ", -1 }, // Latin with marks.
		};
		for (const Ref<TextSystem> &ts : interfaces_with({})) {
			INFO("Interface: ", ts->get_name());
			for (const LetterCase &letter_case : cases) {
				const int found = first_non_letter(ts, letter_case.text);
				CHECK_MESSAGE(found == letter_case.expected_index, vformat("In \"%s\" the first non-letter is at %d, expected %d.", String(letter_case.text), found, letter_case.expected_index));
			}
		}
	}

	TEST_CASE("[TextSystem] Accented letters are reduced to their base letter") {
		for (const Ref<TextSystem> &ts : interfaces_with({})) {
			INFO("Interface: ", ts->get_name());
			for (const BaseLetter &row : ACCENTED_FORMS) {
				for (const char32_t *form = row.forms; *form != 0; form++) {
					CHECK_MESSAGE(ts->strip_diacritics(String::chr(*form)) == String::chr(row.base), vformat("U+%04X should reduce to U+%04X.", int(*form), int(row.base)));
				}
			}
			for (const char32_t *letter = SEPARATE_LETTERS; *letter != 0; letter++) {
				CHECK_MESSAGE(ts->strip_diacritics(String::chr(*letter)) == String::chr(*letter), vformat("U+%04X should stay.", int(*letter)));
			}
		}
	}

	TEST_CASE("[TextSystem] Stripping marks keeps the spaces between words") {
		for (const Ref<TextSystem> &ts : interfaces_with({})) {
			INFO("Interface: ", ts->get_name());
			CHECK(ts->strip_diacritics(U"pêches épinards tomates fraises") == U"peches epinards tomates fraises");
		}
	}

	TEST_CASE("[TextSystem] Arabic vowel marks are stripped from shaped scripts") {
		for (const Ref<TextSystem> &ts : interfaces_with({ TextSystem::FEATURE_SHAPING })) {
			INFO("Interface: ", ts->get_name());
			CHECK(ts->strip_diacritics(U"ٱلسَّلَامُ عَلَيْكُمْ") == U"ٱلسلام عليكم");
		}
	}

	TEST_CASE("[TextSystem] Words break at the spaces of an English sentence") {
		// Offsets of the words are 0 to 14, 15 to 22, 23 to 26, 27 to 38 and 39 to 43.
		const PackedInt32Array expected = { 0, 14, 15, 22, 23, 26, 27, 38, 39, 43 };
		for (const Ref<TextSystem> &ts : interfaces_with({ TextSystem::FEATURE_SIMPLE_LAYOUT })) {
			INFO("Interface: ", ts->get_name());
			CHECK(ts->string_get_word_breaks(U"linguistically similar and effectively form", "en") == expected);
		}
	}

	TEST_CASE("[TextSystem] Words break between the words of a Thai sentence") {
		const PackedInt32Array expected = { 0, 4, 4, 8, 8, 14, 14, 17, 17, 21, 21, 26, 26, 30, 30, 33, 33, 42 };
		for (const Ref<TextSystem> &ts : interfaces_with({ TextSystem::FEATURE_SIMPLE_LAYOUT, TextSystem::FEATURE_BREAK_ITERATORS })) {
			INFO("Interface: ", ts->get_name());
			CHECK(ts->string_get_word_breaks(U"เป็นภาษาราชการและภาษาประจำชาติของประเทศไทย", "th") == expected);
		}
	}

	TEST_CASE("[TextSystem] An emoji after plain text is one character break") {
		// Each code point of the plain text is a character, so the breaks count up from 1
		// to 38. The emoji sequence at the end adds a single break, at 42.
		PackedInt32Array expected;
		for (int offset = 1; offset <= 38; offset++) {
			expected.push_back(offset);
		}
		expected.push_back(42);
		for (const Ref<TextSystem> &ts : interfaces_with({ TextSystem::FEATURE_SIMPLE_LAYOUT, TextSystem::FEATURE_BREAK_ITERATORS })) {
			INFO("Interface: ", ts->get_name());
			CHECK(ts->string_get_character_breaks(U"U+2764 U+FE0F U+200D U+1F525 ; 13.1 # \u2764\uFE0F\u200D\U0001F525", "en") == expected);
		}
	}

	TEST_CASE("[TextSystem] Adding to a shaped text after reading it reshapes it") {
		for (const Ref<TextSystem> &ts : interfaces_with({ TextSystem::FEATURE_SIMPLE_LAYOUT })) {
			INFO("Interface: ", ts->get_name());
			FontStack fonts(ts, { INTER });
			ShapedText text(fonts, "T");
			CHECK_MESSAGE(text.glyph_count() == 1, "Shaping failed, invalid glyph count");

			const bool object_added = ts->shaped_text_add_object(text.rid, "key", Size2(20, 20), INLINE_ALIGNMENT_CENTER, 1, 0.0);
			CHECK_MESSAGE(object_added, "Adding text to the buffer failed.");
			CHECK_MESSAGE(text.glyph_count() == 2, "Shaping failed, invalid glyph count");

			text.append("B");
			CHECK_MESSAGE(text.glyph_count() == 3, "Shaping failed, invalid glyph count");
		}
	}

	TEST_CASE("[TextSystem] An inline object moves with the justified glyphs before it") {
		for (const Ref<TextSystem> &ts : interfaces_with({ TextSystem::FEATURE_SIMPLE_LAYOUT })) {
			INFO("Interface: ", ts->get_name());
			FontStack fonts(ts, { INTER });
			ShapedText text(fonts, "one two ");
			ts->shaped_text_add_object(text.rid, "key", Size2(20, 20), INLINE_ALIGNMENT_CENTER, 1, 0.0);
			text.append(" three four");

			const double natural = ts->shaped_text_get_width(text.rid);
			ts->shaped_text_fit_to_width(text.rid, natural + 60.0, TextSystem::JUSTIFICATION_WORD_BOUND);

			// The object sits after every glyph before it, at the widths the justified run has now.
			const Glyph *glyphs = text.glyphs();
			const int64_t object_glyph = ts->shaped_text_get_object_glyph(text.rid, "key");
			double advance_before_object = 0.0;
			for (int64_t i = 0; i < object_glyph; i++) {
				advance_before_object += glyphs[i].advance * glyphs[i].repeat;
			}
			CHECK(advance_before_object > natural * 0.3);
			CHECK(ts->shaped_text_get_object_rect(text.rid, "key").position.x == doctest::Approx(advance_before_object));
		}
	}

	TEST_CASE("[TextSystem] An outline scales with a font size that is clamped") {
		for (const Ref<TextSystem> &ts : interfaces_with({ TextSystem::FEATURE_FONT_DYNAMIC })) {
			INFO("Interface: ", ts->get_name());
			const RID font = ts->create_font();
			ts->font_set_data_ptr(font, INTER.bytes, INTER.size);
			const int64_t glyph = ts->font_get_glyph_index(font, FONT_SIZE, 'O', 0);

			// Glyphs are rasterized at 2048 px at most. A 4096 px font is drawn at twice that size.
			const double plain = ts->font_get_glyph_size(font, Vector2i(2048, 0), glyph).x;
			const double outlined = ts->font_get_glyph_size(font, Vector2i(2048, 64), glyph).x;
			const double clamped_plain = ts->font_get_glyph_size(font, Vector2i(4096, 0), glyph).x;
			const double clamped_outlined = ts->font_get_glyph_size(font, Vector2i(4096, 128), glyph).x;

			// Glyph rects are in drawn size. Twice the font size and twice the outline grows the rect twice as much.
			CHECK(outlined > plain);
			CHECK(clamped_outlined - clamped_plain == doctest::Approx(2.0 * (outlined - plain)).epsilon(0.05));

			ts->free_rid(font);
		}
	}
}

TEST_CASE("[TextSystem][Editor] Dynamic font import rejects invalid data") {
	Ref<ResourceImporterDynamicFont> importer;
	importer.instantiate();

	List<ResourceImporter::ImportOption> option_list;
	importer->get_import_options("", &option_list);
	HashMap<StringName, Variant> options;
	for (const ResourceImporter::ImportOption &option : option_list) {
		options[option.option.name] = option.default_value;
	}

	const String source = TestUtils::get_temp_path("not_a_font.ttf");
	Ref<FileAccess> file = FileAccess::open(source, FileAccess::WRITE);
	REQUIRE(file.is_valid());
	file->store_string("this is not a font file");
	file.unref();

	MUTE_ERROR_PRINTING;
	const Error err = importer->import(ResourceUID::INVALID_ID, source, TestUtils::get_temp_path("not_a_font"), options, nullptr, nullptr, nullptr);
	UNMUTE_ERROR_PRINTING;
	CHECK(err != OK);
}

} // namespace TestTextSystem

#endif // TOOLS_ENABLED
