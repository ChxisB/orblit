/**************************************************************************/
/*  text_system_advanced_font_priority.cpp                                */

#include "text_system_advanced.h"

TextSystemAdvanced::FontPriorityList::FontPriorityList(const TextSystemAdvanced *in_text_system, const Array &in_fonts, const String &in_language, const String &in_script_code, bool in_color) :
		text_system(in_text_system), language(in_language), script_code(in_script_code), color(in_color), font_count(in_fonts.size()) {
	candidates.reserve(font_count);
	for (uint32_t i = 0; i < font_count; i++) {
		candidates.push_back(Candidate{ in_fonts[i], UNRATED });
	}
	ordered.reserve(font_count);
	if (font_count > 0) {
		ordered.push_back(candidates[0].font);
		candidates[0].rank = TAKEN;
		cursor = 1;
	}
}

// Lower is better. A color run wants a color font before anything else.
int TextSystemAdvanced::FontPriorityList::_rank(const RID &in_font) const {
	if (color && text_system->_font_is_color(in_font)) {
		return 0;
	}
	if (!text_system->_font_is_script_supported(in_font, script_code)) {
		return WORST_RANK;
	}
	return text_system->_font_is_language_supported(in_font, language) ? 0 : 1;
}

// Appends the next font of the best rank still left. Fonts are rated as the
// first pass reaches them, so a font that is never needed is never loaded.
bool TextSystemAdvanced::FontPriorityList::_take_next() {
	while (current_rank <= WORST_RANK) {
		while (cursor < font_count) {
			Candidate &candidate = candidates[cursor++];
			if (candidate.rank == UNRATED) {
				candidate.rank = _rank(candidate.font);
			}
			if (candidate.rank == current_rank) {
				candidate.rank = TAKEN;
				ordered.push_back(candidate.font);
				return true;
			}
		}
		current_rank++;
		cursor = 0;
	}
	return false;
}

RID TextSystemAdvanced::FontPriorityList::operator[](uint32_t in_index) {
	while (in_index >= ordered.size() && _take_next()) {
	}
	return in_index < ordered.size() ? ordered[in_index] : RID();
}
