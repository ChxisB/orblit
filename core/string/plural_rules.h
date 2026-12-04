/**************************************************************************/
/*  plural_rules.h                                                        */

#pragma once

#include "core/containers/lru.h"
#include "core/object/ref_counted.h"

class Expression;

class PluralRules : public Object {
	ORBLIT_SOFTCLASS(PluralRules, Object);

	mutable LRUCache<int, int> cache;

	// These two fields are initialized in the constructor.
	const int nplurals;
	const String plural;

	// Cache temporary variables related to `evaluate()` to make it faster.
	class EQNode : public RefCounted {
		ORBLIT_SOFTCLASS(EQNode, RefCounted);

	public:
		String regex;
		Ref<EQNode> left;
		Ref<EQNode> right;
	};
	Ref<EQNode> equi_tests;
	Ref<Expression> expr;

	int _find_unquoted(const String &in_src, char32_t in_chr) const;
	int _eq_test(const Array &in_input_val, const Ref<EQNode> &in_node_arg, const Variant &in_result) const;
	void _cache_plural_tests(const String &in_plural_rule, Ref<EQNode> &in_node_arg);

	PluralRules(int in_nplurals, const String &in_plural);

public:
	int evaluate(int in_n) const;

	int get_nplurals() const { return nplurals; }
	String get_plural() const { return plural; }

	static PluralRules *parse(const String &in_rules);
};
