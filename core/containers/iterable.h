/**************************************************************************/
/*  iterable.h                                                            */

#pragma once

#include <utility>

template <typename I>
class Iterable {
	I _begin;
	I _end;

public:
	I begin() { return _begin; }
	I end() { return _end; }

	Iterable(I &&in_begin, I &&in_end_arg) :
			_begin(std::move(in_begin)), _end(std::move(in_end_arg)) {}
	Iterable(const I &in_begin, const I &in_end_arg) :
			_begin(in_begin), _end(in_end_arg) {}
};
