#include "level3.hpp"

#include "data_path.hpp"
#include "DrawLines.hpp"

#include <algorithm>

Level3::Level3()
	: exit_texture(data_path("level1/exit.png")),
	  fade_texture(glm::u8vec4(255)),
	  heart_wall_texture(data_path("level3/heart_wall.png")) {
}

std::optional<size_t> Level3::setup(UnderwaterPhysics &physics, Camera2D &camera, size_t player_body,
	std::optional<Body2D> const &belly_contents) {
	physics.bounds_min = glm::vec2(-0.5f * level_length, -0.5f * corridor_height);
	physics.bounds_max = glm::vec2(0.5f * level_length, 0.5f * corridor_height);
	physics.obstacles.clear();
	physics.bodies[player_body].position = glm::vec2(physics.bounds_min.x + entrance_distance, 0.0f);

	exit_box = StaticBox2D{glm::vec2(physics.bounds_max.x - exit_width + exit_shift, physics.bounds_min.y),
		glm::vec2(physics.bounds_max.x + exit_shift, physics.bounds_max.y)};

	camera.view_size = glm::vec2(corridor_height * (16.0f / 9.0f), corridor_height);
	camera.dead_zone = glm::vec2(5.0f, 2.5f);
	camera.follow_speed = 4.0f;
	camera.center = camera.constrain(physics.bodies[player_body].position, physics.bounds_min, physics.bounds_max);
	
	/**
	 * Belly logic of carrying the items to level3 (copied from level2.cpp)
	 */
	std::optional<size_t> carried_body;
	if (belly_contents && (belly_contents->kind == Body2D::Rock || belly_contents->kind == Body2D::Jelly)) {
		Body2D body = *belly_contents;
		body.position = physics.bodies[player_body].position;

		// if a stone, clears its speed and force
		body.velocity = glm::vec2(0.0f);
		body.force = glm::vec2(0.0f);
		body.active = false; //swallowed contents remain hidden
		body.player_spat = false;
		carried_body = physics.bodies.size();
		physics.bodies.push_back(body);
		if (body.kind == Body2D::Jelly) {
			jelly_body = carried_body;
			jellyfish_texture.emplace(data_path("jellyfish.png"));
		}
	}
	return carried_body;
}

void Level3::update(float elapsed, UnderwaterPhysics const &physics, size_t player_body) {
	clock += elapsed;
	if (escaped) {
		end_time += elapsed;
		return;
	}

	//touching the exit starts the ending
	Body2D const &player = physics.bodies[player_body];
	const glm::vec2 offset = player.position - glm::clamp(player.position, exit_box.min, exit_box.max);
	if (player.active && glm::dot(offset, offset) <= player.radius * player.radius) {
		escaped = true;
	}
}

glm::vec3 Level3::prepare_water(Water::Look &look, UnderwaterPhysics const &physics, size_t player_body,
		std::optional<size_t> carried_body) const {
	look.glows.clear();
	look.glows.emplace_back(0.5f * (exit_box.min.x + exit_box.max.x), 0.5f * (exit_box.min.y + exit_box.max.y), exit_glow);
	look.beams.clear();
	look.blockers.clear();
	look.bubble_columns.clear();
	look.glow_radius = glm::vec2(10.0f, 8.0f);
	look.brightness = scene_brightness;
	look.time = clock;

	if (!jelly_body) {
		return glm::vec3(0.0f);
	}

	Body2D const &jelly = physics.bodies[*jelly_body];
	const bool in_belly = carried_body && *carried_body == *jelly_body;
	//a swallowed jelly still lights the player's position
	if (!in_belly && !jelly.active) {
		return glm::vec3(0.0f);
	}

	const glm::vec2 position = in_belly ? physics.bodies[player_body].position : jelly_position(jelly);
	//pulse brightness at the same rate as the drawn jelly
	const float strength = jelly_glow + jelly_glow_pulse * std::sin(clock * 1.3f);
	const glm::vec3 source(position, strength); //x and y are position, z is brightness
	//leave room for the carried light after keeping the nearest scenery lights
	if (look.glows.size() == Water::max_glows) look.glows.pop_back();
	look.glows.push_back(source);
	return source;
}

glm::vec2 Level3::jelly_position(Body2D const &jelly) const {
	//draw up to 0.18 sideways and 0.25 vertically from the fixed physics position
	return jelly.position + glm::vec2(0.18f * std::sin(clock * 0.3f), 0.25f * std::sin(clock * 0.65f));
}

void Level3::draw(DrawSprites const &sprites, glm::mat4 const &world_to_clip, UnderwaterPhysics const &physics) const {
	sprites.draw(exit_texture, world_to_clip, 0.5f * (exit_box.min + exit_box.max), exit_box.max - exit_box.min);

	if (jelly_body && physics.bodies[*jelly_body].active) {
		const float pulse = 1.0f + 0.035f * std::sin(clock * 1.3f);
		sprites.draw(*jellyfish_texture, world_to_clip, jelly_position(physics.bodies[*jelly_body]), glm::vec2(1.8f * pulse, 2.15f / pulse),
			0.04f * std::sin(clock * 0.4f), false, glm::u8vec4(175, 185, 190, 165), 0.0f, DrawSprites::Emissive);
	}
}

void Level3::draw_overlay(DrawSprites const &sprites, glm::mat4 const &world_to_clip,
	glm::vec2 const &view_center, glm::vec2 const &view_size) const {
	//fade in from the white mouth transition
	float entrance = 1.0f - std::min(1.0f, clock / fade_in_time);
	if (entrance > 0.0f) {
		sprites.draw(fade_texture, world_to_clip, view_center, view_size, 0.0f, false,
			glm::u8vec4(255, 255, 255, uint8_t(255.0f * entrance)), 0.0f, DrawSprites::Emissive);
	}
	if (escaped) {
		float black = std::min(1.0f, end_time / fade_out_time);
		sprites.draw(fade_texture, world_to_clip, view_center, view_size, 0.0f, false,
			glm::u8vec4(0, 0, 0, uint8_t(255.0f * black)), 0.0f, DrawSprites::Emissive);
	}

	if (!escaped) return;
	float text = std::clamp((end_time - fade_out_time) / text_fade_time, 0.0f, 1.0f);
	if (text <= 0.0f) return;

	//center the ending text
	DrawLines lines(world_to_clip);
	glm::vec3 text_end;
	lines.draw_text("YOU ESCAPED", glm::vec3(0.0f), glm::vec3(text_height, 0.0f, 0.0f), glm::vec3(0.0f, text_height, 0.0f),
		glm::u8vec4(0xc8, 0xd2, 0xd6, uint8_t(255.0f * text)), &text_end);
	const glm::vec3 shift(view_center - 0.5f * glm::vec2(text_end.x, text_height), 0.0f);
	for (DrawLines::Vertex &vertex : lines.attribs) vertex.Position += shift;
}
