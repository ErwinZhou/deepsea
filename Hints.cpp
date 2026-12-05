#include "Hints.hpp"
#include "DrawLines.hpp"

#include <algorithm>

void draw_centered_hint(glm::mat4 const &world_to_clip, float view_x, float half_width,
	std::string const &text, glm::vec2 center, float text_height, glm::u8vec4 const &color) {
	DrawLines lines(world_to_clip);
	glm::vec3 text_end;
	lines.draw_text(text, glm::vec3(0.0f), glm::vec3(text_height, 0.0f, 0.0f), glm::vec3(0.0f, text_height, 0.0f), color, &text_end);

	// keep each line inside the camera view
	float space = std::max(0.0f, half_width - 0.5f * text_end.x - text_height);
	center.x = std::clamp(center.x, view_x - space, view_x + space);
	glm::vec3 shift = glm::vec3(center - 0.5f * glm::vec2(text_end.x, text_height), 0.0f);
	
	for (DrawLines::Vertex &vertex : lines.attribs) vertex.Position += shift;
}

void draw_puzzle_hint(Hint hint, glm::mat4 const &world_to_clip, glm::vec2 fish,
	glm::vec2 view_center, glm::vec2 view_size) {
	// keep the letters the same size on screen
	constexpr float normal_view_height = 24.0f; // camera height before zooming out
	const float zoom = view_size.y / normal_view_height;
	const float below_fish = 1.3f * zoom; // distance below the player
	const float bottom_margin = 0.6f * zoom; // space above the screen edge

	// wrap the fish's words at spaces
	constexpr size_t line_length = 28; // most letters on one line
	std::string words = hint_text[static_cast<size_t>(hint)];
	std::vector<std::string> rows;

	while (words.size() > line_length) {
		size_t space = words.rfind(' ', line_length);
		if (space == std::string::npos) break;
		rows.push_back(words.substr(0, space));
		words.erase(0, space + 1);
	}
	rows.push_back(words);

	// place the lines below the fish
	const float text_height = 0.46f * zoom; // fit two lines below the final crack
	const float line_spacing = 2.0f * text_height; // leave space below each line
	float bottom = view_center.y - 0.5f * view_size.y + bottom_margin;

	float y = std::max(fish.y - below_fish, bottom + float(rows.size() - 1) * line_spacing);

	for (std::string const &row : rows) {
		draw_centered_hint(world_to_clip, view_center.x, 0.5f * view_size.x, row, {fish.x, y}, text_height, glm::u8vec4(0xc8, 0xd2, 0xd6, 255));
		y -= line_spacing;
	}
}
