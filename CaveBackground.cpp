#include "CaveBackground.hpp"

#include "data_path.hpp"

#include <algorithm>
#include <cmath>

CaveBackground::CaveBackground()
	: background_texture_1(data_path("cavern_background.png")),
	  cavern_texture(data_path("cavern_rock.png")),
	  background_texture_2(data_path("level2/ruins_background.png")),
	  background_texture_3(data_path("level3/inside_fish_background.png")) {
}

void CaveBackground::draw(DrawSprites const &sprites, glm::mat4 const &world_to_clip,
	glm::vec2 const &view_center, glm::vec2 const &view_size,
	glm::vec2 const &bounds_min, glm::vec2 const &bounds_max, int level) const {
	const glm::vec2 half_view = 0.5f * view_size;
	const float middle_y = 0.5f * (bounds_min.y + bounds_max.y);
	auto draw_layer = [&](SpriteTexture const &texture, float parallax, float height, float fade, uint8_t alpha) {
		height = std::max(height, (bounds_max.y - bounds_min.y) + 4.0f);
		const float width = height * float(texture.pixel_size.x) / float(texture.pixel_size.y);
		const glm::vec2 origin(view_center.x * (1.0f - parallax), middle_y);
		const int first = int(std::floor((view_center.x - half_view.x - origin.x) / width));
		const int last = int(std::floor((view_center.x + half_view.x - origin.x) / width));
		for (int i = first; i <= last; ++i) {
			sprites.draw(texture, world_to_clip, origin + glm::vec2((float(i) + 0.5f) * width, 0.0f),
				glm::vec2(width + 0.03f, height), 0.0f, i % 2 != 0,
				glm::u8vec4(255, 255, 255, alpha), fade, DrawSprites::Background);
		}
	};
	if (level == 1) draw_layer(background_texture_1, 0.12f, 28.0f, 0.72f, 255);
	if (level == 2) draw_layer(background_texture_2, 0.12f, 28.0f, 0.72f, 255);
	if (level == 3) draw_layer(background_texture_3, 0.12f, 28.0f, 0.72f, 255);
	draw_layer(cavern_texture, 0.28f, 34.0f, 0.45f, 55);
}

void CaveBackground::draw_pit(DrawSprites const &sprites, glm::mat4 const &world_to_clip,
	glm::vec2 const &bounds_min, glm::vec2 const &bounds_max) const {
	//coral lights the shaft background behind the arms
	sprites.draw(background_texture_1, world_to_clip, 0.5f * (bounds_min + bounds_max), bounds_max - bounds_min,
		0.0f, false, glm::u8vec4(255), 0.72f, DrawSprites::Background);
}

void CaveBackground::draw_fade(DrawSprites const &sprites, glm::mat4 const &world_to_clip,
	glm::vec2 const &view_center, glm::vec2 const &view_size, float amount, int level) const {
	if (amount > 0.0f) {
		const uint8_t alpha = uint8_t(255.0f * std::clamp(amount, 0.0f, 1.0f));
		if (level == 1) sprites.draw(background_texture_1, world_to_clip, view_center, view_size, 0.0f, false, glm::u8vec4(0, 0, 0, alpha));
		if (level == 2) sprites.draw(background_texture_2, world_to_clip, view_center, view_size, 0.0f, false, glm::u8vec4(0, 0, 0, alpha));
		if (level == 3) sprites.draw(background_texture_3, world_to_clip, view_center, view_size, 0.0f, false, glm::u8vec4(0, 0, 0, alpha));
	}
}
