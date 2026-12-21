/**************************************************************************/
/*  os_macos_font_traits.cpp                                              */

#include "os_macos_font_traits.h"

namespace {

// A value applies below its limit. The last entry has no limit.
struct TraitStep {
	int limit;
	double value;
};

constexpr TraitStep weight_steps[] = {
	{ 150, -0.80 },
	{ 250, -0.60 },
	{ 350, -0.40 },
	{ 450, 0.0 },
	{ 550, 0.23 },
	{ 650, 0.30 },
	{ 750, 0.40 },
	{ 850, 0.56 },
	{ 925, 0.62 },
};
constexpr double heaviest_weight = 1.00;

constexpr TraitStep stretch_steps[] = {
	{ 56, -0.5 },
	{ 69, -0.37 },
	{ 81, -0.25 },
	{ 93, -0.13 },
	{ 106, 0.0 },
	{ 137, 0.13 },
	{ 144, 0.25 },
	{ 162, 0.37 },
};
constexpr double widest_stretch = 0.5;

template <size_t count>
double step_value(const TraitStep (&in_steps)[count], int in_style, double in_last) {
	for (const TraitStep &step : in_steps) {
		if (in_style < step.limit) {
			return step.value;
		}
	}
	return in_last;
}

struct GenericFamily {
	const char *css_name;
	const char *font;
};

constexpr GenericFamily generic_families[] = {
	{ "sans-serif", "Helvetica" },
	{ "serif", "Times" },
	{ "monospace", "Courier" },
	{ "fantasy", "Papyrus" },
	{ "cursive", "Apple Chancery" },
};

} // namespace

double macos_font_weight_trait(int in_weight) {
	return step_value(weight_steps, in_weight, heaviest_weight);
}

double macos_font_stretch_trait(int in_stretch) {
	return step_value(stretch_steps, in_stretch, widest_stretch);
}

String macos_generic_font_family(const String &in_font_name) {
	const String lowered = in_font_name.to_lower();
	for (const GenericFamily &family : generic_families) {
		if (lowered == family.css_name) {
			return family.font;
		}
	}
	return in_font_name;
}
