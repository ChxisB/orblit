/**************************************************************************/
/*  project_card.h                                                        */

#pragma once

#include "core/io/image.h"

// The picture a project shows on its card in the project manager.
namespace ProjectCard {

inline constexpr const char *FILE_NAME = "card.png";
inline constexpr int WIDTH = 640;
inline constexpr int HEIGHT = 360;

// The middle of the view at 16:9, scaled to WIDTH by HEIGHT.
[[nodiscard]] Ref<Image> make_image(const Ref<Image> &in_view);

} // namespace ProjectCard
