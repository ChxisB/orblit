/**************************************************************************/
/*  text_forms.h                                                          */

#pragma once

// The String methods take their text as a narrow, a UTF-32 or a wide literal, or as a String.
// These run one expression once per form. The expression reads the variable `text`.
// The literal must be a plain string literal, because the prefixes are pasted on to it.
#define FOR_EACH_TEXT_FORM(m_literal, m_expression) \
	{ \
		const char *text = m_literal; \
		m_expression; \
	} \
	{ \
		const char32_t *text = U##m_literal; \
		m_expression; \
	} \
	{ \
		const wchar_t *text = L##m_literal; \
		m_expression; \
	} \
	{ \
		const String text = m_literal; \
		m_expression; \
	}

// The same for a method that takes two texts. The expression reads `first` and `second`.
#define FOR_EACH_TEXT_FORM_PAIR(m_first, m_second, m_expression) \
	{ \
		const char *first = m_first; \
		const char *second = m_second; \
		m_expression; \
	} \
	{ \
		const char32_t *first = U##m_first; \
		const char32_t *second = U##m_second; \
		m_expression; \
	} \
	{ \
		const wchar_t *first = L##m_first; \
		const wchar_t *second = L##m_second; \
		m_expression; \
	} \
	{ \
		const String first = m_first; \
		const String second = m_second; \
		m_expression; \
	}
