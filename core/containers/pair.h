/**************************************************************************/
/*  pair.h                                                                */

#pragma once

#include "core/typedefs.h"

template <typename F, typename S>
struct Pair {
	F first{};
	S second{};

	constexpr Pair() = default;
	constexpr Pair(const F &in_first, const S &in_second) :
			first(in_first), second(in_second) {}

	constexpr bool operator==(const Pair &in_other) const { return first == in_other.first && second == in_other.second; }
	constexpr bool operator!=(const Pair &in_other) const { return first != in_other.first || second != in_other.second; }
	constexpr bool operator<(const Pair &in_other) const { return first == in_other.first ? (second < in_other.second) : (first < in_other.first); }
	constexpr bool operator<=(const Pair &in_other) const { return first == in_other.first ? (second <= in_other.second) : (first < in_other.first); }
	constexpr bool operator>(const Pair &in_other) const { return first == in_other.first ? (second > in_other.second) : (first > in_other.first); }
	constexpr bool operator>=(const Pair &in_other) const { return first == in_other.first ? (second >= in_other.second) : (first > in_other.first); }
};

template <typename F, typename S>
struct PairSort {
	constexpr bool operator()(const Pair<F, S> &in_lhs, const Pair<F, S> &in_rhs) const {
		return in_lhs < in_rhs;
	}
};

// Pair is zero-constructible if and only if both constrained types are zero-constructible.
template <typename F, typename S>
struct is_zero_constructible<Pair<F, S>> : std::conjunction<is_zero_constructible<F>, is_zero_constructible<S>> {};

template <typename K, typename V>
struct KeyValue {
	const K key{};
	V value{};

	KeyValue &operator=(const KeyValue &in_kv) = delete;
	KeyValue &operator=(KeyValue &&in_kv) = delete;

	constexpr KeyValue(const KeyValue &in_kv) = default;
	constexpr KeyValue(KeyValue &&in_kv) = default;
	constexpr KeyValue(const K &in_key, const V &in_value) :
			key(in_key), value(in_value) {}
	constexpr KeyValue(const Pair<K, V> &in_pair) :
			key(in_pair.first), value(in_pair.second) {}

	constexpr bool operator==(const KeyValue &in_other) const { return key == in_other.key && value == in_other.value; }
	constexpr bool operator!=(const KeyValue &in_other) const { return key != in_other.key || value != in_other.value; }
	constexpr bool operator<(const KeyValue &in_other) const { return key == in_other.key ? (value < in_other.value) : (key < in_other.key); }
	constexpr bool operator<=(const KeyValue &in_other) const { return key == in_other.key ? (value <= in_other.value) : (key < in_other.key); }
	constexpr bool operator>(const KeyValue &in_other) const { return key == in_other.key ? (value > in_other.value) : (key > in_other.key); }
	constexpr bool operator>=(const KeyValue &in_other) const { return key == in_other.key ? (value >= in_other.value) : (key > in_other.key); }
};

template <typename K, typename V>
struct KeyValueSort {
	constexpr bool operator()(const KeyValue<K, V> &in_lhs, const KeyValue<K, V> &in_rhs) const {
		return in_lhs.key < in_rhs.key;
	}
};

// KeyValue is zero-constructible if and only if both constrained types are zero-constructible.
template <typename K, typename V>
struct is_zero_constructible<KeyValue<K, V>> : std::conjunction<is_zero_constructible<K>, is_zero_constructible<V>> {};
