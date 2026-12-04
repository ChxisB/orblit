/**************************************************************************/
/*  gltf_template_convert.h                                               */

#pragma once

#include "core/containers/hash_set.h"
#include "core/variant/array.h"
#include "core/variant/dictionary.h"
#include "core/variant/typed_array.h"

namespace GLTFTemplateConvert {
template <typename T>
static TypedArray<T> to_array(const Vector<T> &in_inp) {
	TypedArray<T> ret;
	for (int i = 0; i < in_inp.size(); i++) {
		ret.push_back(in_inp[i]);
	}
	return ret;
}

template <typename T>
static TypedArray<T> to_array(const HashSet<T> &in_inp) {
	TypedArray<T> ret;
	typename HashSet<T>::Iterator elem = in_inp.begin();
	while (elem) {
		ret.push_back(*elem);
		++elem;
	}
	return ret;
}

template <typename T>
static void set_from_array(Vector<T> &out_out, const Array &in_inp) {
	out_out.clear();
	for (int i = 0; i < in_inp.size(); i++) {
		out_out.push_back(in_inp[i]);
	}
}

template <typename T>
static void set_from_array(HashSet<T> &out_out, const TypedArray<T> &in_inp) {
	out_out.clear();
	for (int i = 0; i < in_inp.size(); i++) {
		out_out.insert(in_inp[i]);
	}
}

template <typename K, typename V>
static Dictionary to_dictionary(const HashMap<K, V> &in_inp) {
	Dictionary ret;
	for (const KeyValue<K, V> &E : in_inp) {
		ret[E.key] = E.value;
	}
	return ret;
}

template <typename K, typename V>
static void set_from_dictionary(HashMap<K, V> &out_out, const Dictionary &in_inp) {
	out_out.clear();
	for (const KeyValue<Variant, Variant> &kv : in_inp) {
		out_out[kv.key] = kv.value;
	}
}
} //namespace GLTFTemplateConvert
