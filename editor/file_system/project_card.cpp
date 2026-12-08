/**************************************************************************/
/*  project_card.cpp                                                      */

#include "project_card.h"

Ref<Image> ProjectCard::make_image(const Ref<Image> &in_view) {
	Ref<Image> card = in_view->duplicate();
	card->convert(Image::FORMAT_RGB8);
	const int width = MIN(card->get_width(), card->get_height() * WIDTH / HEIGHT);
	// A view a few pixels high would round to no rows.
	const int height = MAX(1, width * HEIGHT / WIDTH);
	card->crop_from_point((card->get_width() - width) / 2, (card->get_height() - height) / 2, width, height);
	card->resize(WIDTH, HEIGHT, Image::INTERPOLATE_LANCZOS);
	return card;
}
