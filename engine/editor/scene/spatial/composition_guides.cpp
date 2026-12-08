/**************************************************************************/
/*  composition_guides.cpp                                                */

#include "composition_guides.h"

namespace CompositionGuides {

Rect2 get_frame(const Size2 &p_size, real_t p_ratio) {
	if (p_ratio <= 0 || p_size.x <= 0 || p_size.y <= 0) {
		return Rect2(Point2(), p_size);
	}
	Size2 frame = p_size;
	if (p_size.x / p_size.y > p_ratio) {
		frame.x = p_size.y * p_ratio;
	} else {
		frame.y = p_size.x / p_ratio;
	}
	return Rect2((p_size - frame) / 2, frame);
}

Vector<Rect2> get_mask(const Size2 &p_size, const Rect2 &p_frame) {
	// A strip under half a pixel is not worth a draw.
	constexpr real_t MIN_STRIP = 0.5;
	const Point2 end = p_frame.get_end();
	Vector<Rect2> mask;
	if (p_frame.position.x > MIN_STRIP) {
		mask.push_back(Rect2(0, 0, p_frame.position.x, p_size.y));
		mask.push_back(Rect2(end.x, 0, p_size.x - end.x, p_size.y));
	}
	if (p_frame.position.y > MIN_STRIP) {
		mask.push_back(Rect2(0, 0, p_size.x, p_frame.position.y));
		mask.push_back(Rect2(0, end.y, p_size.x, p_size.y - end.y));
	}
	return mask;
}

Vector<Point2> get_lines(const Rect2 &p_frame, int p_guides) {
	const Point2 begin = p_frame.position;
	const Point2 end = p_frame.get_end();
	const Point2 center = p_frame.get_center();
	Vector<Point2> lines;
	const auto add = [&lines](const Point2 &p_from, const Point2 &p_to) {
		lines.push_back(p_from);
		lines.push_back(p_to);
	};
	if (p_guides & (1 << GUIDE_THIRDS)) {
		for (int i = 1; i < 3; i++) {
			const Point2 at = begin + p_frame.size * i / 3;
			add(Point2(at.x, begin.y), Point2(at.x, end.y));
			add(Point2(begin.x, at.y), Point2(end.x, at.y));
		}
	}
	if (p_guides & (1 << GUIDE_CENTER)) {
		add(Point2(center.x, begin.y), Point2(center.x, end.y));
		add(Point2(begin.x, center.y), Point2(end.x, center.y));
	}
	if (p_guides & (1 << GUIDE_DIAGONALS)) {
		add(begin, end);
		add(Point2(end.x, begin.y), Point2(begin.x, end.y));
	}
	if (p_guides & (1 << GUIDE_SQUARE)) {
		const Rect2 square(center - Size2(1, 1) * MIN(p_frame.size.x, p_frame.size.y) / 2, Size2(1, 1) * MIN(p_frame.size.x, p_frame.size.y));
		const Point2 square_end = square.get_end();
		add(square.position, Point2(square_end.x, square.position.y));
		add(Point2(square_end.x, square.position.y), square_end);
		add(square_end, Point2(square.position.x, square_end.y));
		add(Point2(square.position.x, square_end.y), square.position);
	}
	return lines;
}

} // namespace CompositionGuides
