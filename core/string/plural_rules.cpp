/**************************************************************************/
/*  plural_rules.cpp                                                      */

#include "plural_rules.h"

#include "core/math/expression.h"

int PluralRules::_eq_test(const Array &in_input_val, const Ref<EQNode> &in_node_arg, const Variant &in_result) const {
	if (in_node_arg.is_null()) {
		return in_result;
	}

	static const Vector<String> input_name = { "n" };

	Error err = expr->parse(in_node_arg->regex, input_name);
	RETURN_VALUE_IF_MSG(err != OK, 0, vformat("Cannot parse expression \"%s\". Error: %s", in_node_arg->regex, expr->get_error_text()));

	Variant result = expr->execute(in_input_val);
	RETURN_VALUE_IF_MSG(expr->has_execute_failed(), 0, vformat("Cannot evaluate expression \"%s\".", in_node_arg->regex));

	if (bool(result)) {
		return _eq_test(in_input_val, in_node_arg->left, result);
	} else {
		return _eq_test(in_input_val, in_node_arg->right, result);
	}
}

int PluralRules::_find_unquoted(const String &in_src, char32_t in_chr) const {
	const int len = in_src.length();
	if (len == 0) {
		return -1;
	}

	const char32_t *src = in_src.get_data();
	bool in_quote = false;
	for (int i = 0; i < len; i++) {
		if (in_quote) {
			if (src[i] == ')') {
				in_quote = false;
			}
		} else {
			if (src[i] == '(') {
				in_quote = true;
			} else if (src[i] == in_chr) {
				return i;
			}
		}
	}

	return -1;
}

void PluralRules::_cache_plural_tests(const String &in_plural_rule, Ref<EQNode> &in_node_arg) {
	// Some examples of in_plural_rule passed in can have the form:
	// "n==0 ? 0 : n==1 ? 1 : n==2 ? 2 : n%100>=3 && n%100<=10 ? 3 : n%100>=11 && n%100<=99 ? 4 : 5" (Arabic)
	// "n >= 2" (French) // When evaluating the last, especially careful with this one.
	// "n != 1" (English)

	String rule = in_plural_rule;
	if (rule.begins_with("(") && rule.ends_with(")")) {
		int bcount = 0;
		for (int i = 1; i < rule.length() - 1 && bcount >= 0; i++) {
			if (rule[i] == '(') {
				bcount++;
			} else if (rule[i] == ')') {
				bcount--;
			}
		}
		if (bcount == 0) {
			rule = rule.substr(1, rule.length() - 2);
		}
	}

	int first_ques_mark = _find_unquoted(rule, '?');
	int first_colon = _find_unquoted(rule, ':');

	if (first_ques_mark == -1) {
		in_node_arg->regex = rule.strip_edges();
		return;
	}

	in_node_arg->regex = rule.substr(0, first_ques_mark).strip_edges();

	in_node_arg->left.instantiate();
	_cache_plural_tests(rule.substr(first_ques_mark + 1, first_colon - first_ques_mark - 1).strip_edges(), in_node_arg->left);
	in_node_arg->right.instantiate();
	_cache_plural_tests(rule.substr(first_colon + 1).strip_edges(), in_node_arg->right);
}

int PluralRules::evaluate(int in_n) const {
	const int *cached = cache.getptr(in_n);
	if (cached) {
		return *cached;
	}

	const Array &input_val = { in_n };
	int index = _eq_test(input_val, equi_tests, 0);
	cache.insert(in_n, index);
	return index;
}

PluralRules::PluralRules(int in_nplurals, const String &in_plural) :
		nplurals(in_nplurals),
		plural(in_plural) {
	equi_tests.instantiate();
	_cache_plural_tests(plural, equi_tests);

	expr.instantiate();
}

PluralRules *PluralRules::parse(const String &in_rules) {
	// `in_rules` should be in the format "nplurals=<N>; plural=<Expression>;".

	const int nplurals_eq = in_rules.find_char('=');
	RETURN_VALUE_IF_MSG(nplurals_eq == -1, nullptr, "Invalid plural rules format. Missing equal sign for `nplurals`.");

	const int nplurals_semi_col = in_rules.find_char(';', nplurals_eq);
	RETURN_VALUE_IF_MSG(nplurals_semi_col == -1, nullptr, "Invalid plural rules format. Missing semicolon for `nplurals`.");

	const String nplurals_str = in_rules.substr(nplurals_eq + 1, nplurals_semi_col - (nplurals_eq + 1)).strip_edges();
	RETURN_VALUE_IF_MSG(!nplurals_str.is_valid_int(), nullptr, "Invalid plural rules format. `nplurals` should be an integer.");

	const int nplurals = nplurals_str.to_int();
	RETURN_VALUE_IF_MSG(nplurals < 1, nullptr, "Invalid plural rules format. `nplurals` should be at least 1.");

	const int expression_eq = in_rules.find_char('=', nplurals_semi_col + 1);
	RETURN_VALUE_IF_MSG(expression_eq == -1, nullptr, "Invalid plural rules format. Missing equal sign for `plural`.");

	int expression_end = in_rules.rfind_char(';');
	if (expression_end == -1) {
		PRINT_WARNING("Invalid plural rules format. Missing semicolon at the end of `plural` expression. Assuming ends at the end of the string.");
		expression_end = in_rules.length();
	}

	const int expression_start = expression_eq + 1;
	RETURN_VALUE_IF_MSG(expression_end <= expression_start, nullptr, "Invalid plural rules format. `plural` expression is empty.");

	const String &plural = in_rules.substr(expression_start, expression_end - expression_start).strip_edges();
	return heap_new(PluralRules(nplurals, plural));
}
