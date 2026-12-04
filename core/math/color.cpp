/**************************************************************************/
/*  color.cpp                                                             */

#include "color.h"

#include "core/containers/hash_map.h"
#include "core/math/color_names.inc"
#include "core/math/math_funcs.h"
#include "core/string/ustring.h"

#include <plugins/misc/ok_color.h>

uint32_t Color::to_argb32() const {
	uint32_t c = (uint8_t)Math::round(a * 255.0f);
	c <<= 8;
	c |= (uint8_t)Math::round(r * 255.0f);
	c <<= 8;
	c |= (uint8_t)Math::round(g * 255.0f);
	c <<= 8;
	c |= (uint8_t)Math::round(b * 255.0f);

	return c;
}

uint32_t Color::to_abgr32() const {
	uint32_t c = (uint8_t)Math::round(a * 255.0f);
	c <<= 8;
	c |= (uint8_t)Math::round(b * 255.0f);
	c <<= 8;
	c |= (uint8_t)Math::round(g * 255.0f);
	c <<= 8;
	c |= (uint8_t)Math::round(r * 255.0f);

	return c;
}

uint32_t Color::to_rgba32() const {
	uint32_t c = (uint8_t)Math::round(r * 255.0f);
	c <<= 8;
	c |= (uint8_t)Math::round(g * 255.0f);
	c <<= 8;
	c |= (uint8_t)Math::round(b * 255.0f);
	c <<= 8;
	c |= (uint8_t)Math::round(a * 255.0f);

	return c;
}

uint64_t Color::to_abgr64() const {
	uint64_t c = (uint16_t)Math::round(a * 65535.0f);
	c <<= 16;
	c |= (uint16_t)Math::round(b * 65535.0f);
	c <<= 16;
	c |= (uint16_t)Math::round(g * 65535.0f);
	c <<= 16;
	c |= (uint16_t)Math::round(r * 65535.0f);

	return c;
}

uint64_t Color::to_argb64() const {
	uint64_t c = (uint16_t)Math::round(a * 65535.0f);
	c <<= 16;
	c |= (uint16_t)Math::round(r * 65535.0f);
	c <<= 16;
	c |= (uint16_t)Math::round(g * 65535.0f);
	c <<= 16;
	c |= (uint16_t)Math::round(b * 65535.0f);

	return c;
}

uint64_t Color::to_rgba64() const {
	uint64_t c = (uint16_t)Math::round(r * 65535.0f);
	c <<= 16;
	c |= (uint16_t)Math::round(g * 65535.0f);
	c <<= 16;
	c |= (uint16_t)Math::round(b * 65535.0f);
	c <<= 16;
	c |= (uint16_t)Math::round(a * 65535.0f);

	return c;
}

void _append_hex(float in_val, char32_t *out_string) {
	int v = Math::round(in_val * 255.0f);
	v = CLAMP(v, 0, 255);

	out_string[0] = hex_char_table_lower[(v >> 4) & 0xF];
	out_string[1] = hex_char_table_lower[v & 0xF];
}

String Color::to_html(bool in_alpha) const {
	String txt;
	txt.resize_uninitialized(in_alpha ? 9 : 7);
	char32_t *ptr = txt.ptrw();

	_append_hex(r, ptr + 0);
	_append_hex(g, ptr + 2);
	_append_hex(b, ptr + 4);
	if (in_alpha) {
		_append_hex(a, ptr + 6);
	}
	ptr[txt.size() - 1] = '\0';

	return txt;
}

float Color::get_h() const {
	float min = MIN(r, g);
	min = MIN(min, b);
	float max = MAX(r, g);
	max = MAX(max, b);

	float delta = max - min;

	if (delta == 0.0f) {
		return 0.0f;
	}

	float h;
	if (r == max) {
		h = (g - b) / delta; // between yellow & magenta
	} else if (g == max) {
		h = 2 + (b - r) / delta; // between cyan & yellow
	} else {
		h = 4 + (r - g) / delta; // between magenta & cyan
	}

	h /= 6.0f;
	if (h < 0.0f) {
		h += 1.0f;
	}

	return h;
}

float Color::get_s() const {
	float min = MIN(r, g);
	min = MIN(min, b);
	float max = MAX(r, g);
	max = MAX(max, b);

	float delta = max - min;

	return (max != 0.0f) ? (delta / max) : 0.0f;
}

float Color::get_v() const {
	float max = MAX(r, g);
	max = MAX(max, b);
	return max;
}

void Color::set_hsv(float in_h_arg, float in_s, float in_v_arg, float in_alpha) {
	int i;
	float f, p, q, t;
	a = in_alpha;

	if (in_s == 0.0f) {
		// Achromatic (gray)
		r = g = b = in_v_arg;
		return;
	}

	in_h_arg *= 6.0f;
	in_h_arg = Math::fmod(in_h_arg, 6);
	i = Math::floor(in_h_arg);

	f = in_h_arg - i;
	p = in_v_arg * (1.0f - in_s);
	q = in_v_arg * (1.0f - in_s * f);
	t = in_v_arg * (1.0f - in_s * (1.0f - f));

	switch (i) {
		case 0: // Red is the dominant color
			r = in_v_arg;
			g = t;
			b = p;
			break;
		case 1: // Green is the dominant color
			r = q;
			g = in_v_arg;
			b = p;
			break;
		case 2:
			r = p;
			g = in_v_arg;
			b = t;
			break;
		case 3: // Blue is the dominant color
			r = p;
			g = q;
			b = in_v_arg;
			break;
		case 4:
			r = t;
			g = p;
			b = in_v_arg;
			break;
		default: // (5) Red is the dominant color
			r = in_v_arg;
			g = p;
			b = q;
			break;
	}
}

void Color::set_ok_hsl(float in_h_arg, float in_s, float in_l_arg, float in_alpha) {
	ok_color::HSL hsl;
	hsl.h = in_h_arg;
	hsl.s = in_s;
	hsl.l = in_l_arg;
	ok_color::RGB rgb = ok_color::okhsl_to_srgb(hsl);
	Color c = Color(rgb.r, rgb.g, rgb.b, in_alpha).clamp();
	r = c.r;
	g = c.g;
	b = c.b;
	a = c.a;
}

void Color::set_ok_hsv(float in_h_arg, float in_s, float in_v_arg, float in_alpha) {
	ok_color::HSV hsv;
	hsv.h = in_h_arg;
	hsv.s = in_s;
	hsv.v = in_v_arg;
	ok_color::RGB rgb = ok_color::okhsv_to_srgb(hsv);
	Color c = Color(rgb.r, rgb.g, rgb.b, in_alpha).clamp();
	r = c.r;
	g = c.g;
	b = c.b;
	a = c.a;
}

bool Color::is_equal_approx(const Color &in_color) const {
	return Math::is_equal_approx(r, in_color.r) && Math::is_equal_approx(g, in_color.g) && Math::is_equal_approx(b, in_color.b) && Math::is_equal_approx(a, in_color.a);
}

bool Color::is_same(const Color &in_color) const {
	return Math::is_same(r, in_color.r) && Math::is_same(g, in_color.g) && Math::is_same(b, in_color.b) && Math::is_same(a, in_color.a);
}

Color Color::clamp(const Color &in_min, const Color &in_max) const {
	return Color(
			CLAMP(r, in_min.r, in_max.r),
			CLAMP(g, in_min.g, in_max.g),
			CLAMP(b, in_min.b, in_max.b),
			CLAMP(a, in_min.a, in_max.a));
}

void Color::invert() {
	r = 1.0f - r;
	g = 1.0f - g;
	b = 1.0f - b;
}

Color Color::hex(uint32_t in_hex) {
	float a = (in_hex & 0xFF) / 255.0f;
	in_hex >>= 8;
	float b = (in_hex & 0xFF) / 255.0f;
	in_hex >>= 8;
	float g = (in_hex & 0xFF) / 255.0f;
	in_hex >>= 8;
	float r = (in_hex & 0xFF) / 255.0f;

	return Color(r, g, b, a);
}

Color Color::hex64(uint64_t in_hex) {
	float a = (in_hex & 0xFFFF) / 65535.0f;
	in_hex >>= 16;
	float b = (in_hex & 0xFFFF) / 65535.0f;
	in_hex >>= 16;
	float g = (in_hex & 0xFFFF) / 65535.0f;
	in_hex >>= 16;
	float r = (in_hex & 0xFFFF) / 65535.0f;

	return Color(r, g, b, a);
}

static int _parse_col4(const String &in_str, int in_ofs) {
	char character = in_str[in_ofs];

	if (character >= '0' && character <= '9') {
		return character - '0';
	} else if (character >= 'a' && character <= 'f') {
		return character + (10 - 'a');
	} else if (character >= 'A' && character <= 'F') {
		return character + (10 - 'A');
	}
	return -1;
}

static int _parse_col8(const String &in_str, int in_ofs) {
	return _parse_col4(in_str, in_ofs) * 16 + _parse_col4(in_str, in_ofs + 1);
}

Color Color::inverted() const {
	Color c = *this;
	c.invert();
	return c;
}

Color Color::html(const String &in_rgba) {
	if (in_rgba.is_empty()) {
		return Color();
	}

	const int current_pos = (in_rgba[0] == '#') ? 1 : 0;
	const int num_of_digits = in_rgba.length() - current_pos;

	float r, g, b, a = 1.0f;

	if (num_of_digits == 3) {
		// #rgb
		r = _parse_col4(in_rgba, current_pos) / 15.0f;
		g = _parse_col4(in_rgba, current_pos + 1) / 15.0f;
		b = _parse_col4(in_rgba, current_pos + 2) / 15.0f;
	} else if (num_of_digits == 4) {
		r = _parse_col4(in_rgba, current_pos) / 15.0f;
		g = _parse_col4(in_rgba, current_pos + 1) / 15.0f;
		b = _parse_col4(in_rgba, current_pos + 2) / 15.0f;
		a = _parse_col4(in_rgba, current_pos + 3) / 15.0f;
	} else if (num_of_digits == 6) {
		r = _parse_col8(in_rgba, current_pos) / 255.0f;
		g = _parse_col8(in_rgba, current_pos + 2) / 255.0f;
		b = _parse_col8(in_rgba, current_pos + 4) / 255.0f;
	} else if (num_of_digits == 8) {
		r = _parse_col8(in_rgba, current_pos) / 255.0f;
		g = _parse_col8(in_rgba, current_pos + 2) / 255.0f;
		b = _parse_col8(in_rgba, current_pos + 4) / 255.0f;
		a = _parse_col8(in_rgba, current_pos + 6) / 255.0f;
	} else {
		RETURN_VALUE_AFTER_ERROR_MSG(Color(), "Invalid color code: " + in_rgba + ".");
	}

	RETURN_VALUE_IF_MSG(r < 0.0f, Color(), "Invalid color code: " + in_rgba + ".");
	RETURN_VALUE_IF_MSG(g < 0.0f, Color(), "Invalid color code: " + in_rgba + ".");
	RETURN_VALUE_IF_MSG(b < 0.0f, Color(), "Invalid color code: " + in_rgba + ".");
	RETURN_VALUE_IF_MSG(a < 0.0f, Color(), "Invalid color code: " + in_rgba + ".");

	return Color(r, g, b, a);
}

bool Color::html_is_valid(const String &in_color) {
	String color = in_color;

	if (color.is_empty()) {
		return false;
	}

	const int current_pos = (color[0] == '#') ? 1 : 0;
	const int len = color.length();
	const int num_of_digits = len - current_pos;
	if (!(num_of_digits == 3 || num_of_digits == 4 || num_of_digits == 6 || num_of_digits == 8)) {
		return false;
	}

	// Check if each hex digit is valid.
	for (int i = current_pos; i < len; i++) {
		if (!is_hex_digit(in_color[i])) {
			return false;
		}
	}

	return true;
}

Color Color::named(const String &in_name_arg) {
	int idx = find_named_color(in_name_arg);
	if (idx == -1) {
		RETURN_VALUE_AFTER_ERROR_MSG(Color(), "Invalid color name: " + in_name_arg + ".");
	}
	return named_colors[idx].color;
}

Color Color::named(const String &in_name_arg, const Color &in_default) {
	int idx = find_named_color(in_name_arg);
	if (idx == -1) {
		return in_default;
	}
	return named_colors[idx].color;
}

int Color::find_named_color(const String &in_name_arg) {
	String name = in_name_arg;
	// Normalize name.
	name = name.remove_chars(" -_'.");
	name = name.to_upper();

	static HashMap<String, int> named_colors_hashmap;
	if (unlikely(named_colors_hashmap.is_empty())) {
		const int named_color_count = get_named_color_count();
		for (int i = 0; i < named_color_count; i++) {
			named_colors_hashmap[String(named_colors[i].name).remove_char('_')] = i;
		}
	}

	const HashMap<String, int>::ConstIterator E = named_colors_hashmap.find(name);
	if (E) {
		return E->value;
	}

	return -1;
}

int Color::get_named_color_count() {
	return std_size(named_colors);
}

String Color::get_named_color_name(int in_idx_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, get_named_color_count(), "");
	return named_colors[in_idx_arg].name;
}

Color Color::get_named_color(int in_idx_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, get_named_color_count(), Color());
	return named_colors[in_idx_arg].color;
}

// For a version that errors on invalid values instead of returning
// a default color, use the Color(String) constructor instead.
Color Color::from_string(const String &in_string_arg, const Color &in_default) {
	if (html_is_valid(in_string_arg)) {
		return html(in_string_arg);
	} else {
		return named(in_string_arg, in_default);
	}
}

Color Color::from_hsv(float in_h_arg, float in_s, float in_v_arg, float in_alpha) {
	Color c;
	c.set_hsv(in_h_arg, in_s, in_v_arg, in_alpha);
	return c;
}

Color Color::from_rgbe9995(uint32_t in_rgbe) {
	float r = in_rgbe & 0x1ff;
	float g = (in_rgbe >> 9) & 0x1ff;
	float b = (in_rgbe >> 18) & 0x1ff;
	float e = (in_rgbe >> 27);
	float m = Math::pow(2.0f, e - 15.0f - 9.0f);

	float rd = r * m;
	float gd = g * m;
	float bd = b * m;

	return Color(rd, gd, bd, 1.0f);
}

Color Color::from_rgba8(int64_t in_r8, int64_t in_g8, int64_t in_b8, int64_t in_a8) {
	return Color(in_r8 / 255.0f, in_g8 / 255.0f, in_b8 / 255.0f, in_a8 / 255.0f);
}

Color::operator String() const {
	return "(" + String::num(r, 4) + ", " + String::num(g, 4) + ", " + String::num(b, 4) + ", " + String::num(a, 4) + ")";
}

Color Color::from_ok_hsl(float in_h_arg, float in_s, float in_l_arg, float in_alpha) {
	Color c;
	c.set_ok_hsl(in_h_arg, in_s, in_l_arg, in_alpha);
	return c;
}

Color Color::from_ok_hsv(float in_h_arg, float in_s, float in_l_arg, float in_alpha) {
	Color c;
	c.set_ok_hsv(in_h_arg, in_s, in_l_arg, in_alpha);
	return c;
}

float Color::get_ok_hsl_h() const {
	ok_color::RGB rgb;
	rgb.r = r;
	rgb.g = g;
	rgb.b = b;
	ok_color::HSL ok_hsl = ok_color::srgb_to_okhsl(rgb);
	if (Math::is_nan(ok_hsl.h)) {
		return 0.0f;
	}
	return CLAMP(ok_hsl.h, 0.0f, 1.0f);
}

float Color::get_ok_hsl_s() const {
	ok_color::RGB rgb;
	rgb.r = r;
	rgb.g = g;
	rgb.b = b;
	ok_color::HSL ok_hsl = ok_color::srgb_to_okhsl(rgb);
	if (Math::is_nan(ok_hsl.s)) {
		return 0.0f;
	}
	return CLAMP(ok_hsl.s, 0.0f, 1.0f);
}

float Color::get_ok_hsl_l() const {
	ok_color::RGB rgb;
	rgb.r = r;
	rgb.g = g;
	rgb.b = b;
	ok_color::HSL ok_hsl = ok_color::srgb_to_okhsl(rgb);
	if (Math::is_nan(ok_hsl.l)) {
		return 0.0f;
	}
	return CLAMP(ok_hsl.l, 0.0f, 1.0f);
}
