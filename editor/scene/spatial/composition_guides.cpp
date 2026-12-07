/**************************************************************************/
/*  composition_guides.cpp                                                */

#include "composition_guides.h"

namespace CompositionGuides {

Rect2 get_frame(const Size2 &in_size_arg, real_t in_ratio) {
	if (in_ratio <= 0 || in_size_arg.x <= 0 || in_size_arg.y <= 0) {
		return Rect2(Point2(), in_size_arg);
	}
	Size2 frame = in_size_arg;
	if (in_size_arg.x / in_size_arg.y > in_ratio) {
		frame.x = in_size_arg.y * in_ratio;
	} else {
		frame.y = in_size_arg.x / in_ratio;
	}
	return Rect2((in_size_arg - frame) / 2, frame);
}

Vector<Rect2> get_mask(const Size2 &in_size_arg, const Rect2 &in_frame_arg) {
	// A strip under half a pixel is not worth a draw.
	constexpr real_t MIN_STRIP = 0.5;
	const Point2 end = in_frame_arg.get_end();
	Vector<Rect2> mask;
	if (in_frame_arg.position.x > MIN_STRIP) {
		mask.push_back(Rect2(0, 0, in_frame_arg.position.x, in_size_arg.y));
		mask.push_back(Rect2(end.x, 0, in_size_arg.x - end.x, in_size_arg.y));
	}
	if (in_frame_arg.position.y > MIN_STRIP) {
		mask.push_back(Rect2(0, 0, in_size_arg.x, in_frame_arg.position.y));
		mask.push_back(Rect2(0, end.y, in_size_arg.x, in_size_arg.y - end.y));
	}
	return mask;
}

Vector<Point2> get_lines(const Rect2 &in_frame_arg, int in_guides) {
	const Point2 begin = in_frame_arg.position;
	const Point2 end = in_frame_arg.get_end();
	const Point2 center = in_frame_arg.get_center();
	Vector<Point2> lines;
	const auto add = [&lines](const Point2 &in_from, const Point2 &in_to) {
		lines.push_back(in_from);
		lines.push_back(in_to);
	};
	if (in_guides & (1 << GUIDE_THIRDS)) {
		for (int i = 1; i < 3; i++) {
			const Point2 at = begin + in_frame_arg.size * i / 3;
			add(Point2(at.x, begin.y), Point2(at.x, end.y));
			add(Point2(begin.x, at.y), Point2(end.x, at.y));
		}
	}
	if (in_guides & (1 << GUIDE_CENTER)) {
		add(Point2(center.x, begin.y), Point2(center.x, end.y));
		add(Point2(begin.x, center.y), Point2(end.x, center.y));
	}
	if (in_guides & (1 << GUIDE_DIAGONALS)) {
		add(begin, end);
		add(Point2(end.x, begin.y), Point2(begin.x, end.y));
	}
	if (in_guides & (1 << GUIDE_SQUARE)) {
		const Rect2 square(center - Size2(1, 1) * MIN(in_frame_arg.size.x, in_frame_arg.size.y) / 2, Size2(1, 1) * MIN(in_frame_arg.size.x, in_frame_arg.size.y));
		const Point2 square_end = square.get_end();
		add(square.position, Point2(square_end.x, square.position.y));
		add(Point2(square_end.x, square.position.y), square_end);
		add(square_end, Point2(square.position.x, square_end.y));
		add(Point2(square.position.x, square_end.y), square.position);
	}
	return lines;
}

} // namespace CompositionGuides
