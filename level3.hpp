#pragma once

#include "Camera2D.hpp"
#include "DrawSprites.hpp"
#include "UnderwaterPhysics.hpp"
#include "Water.hpp"
#include "Sound.hpp"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

//the final passage after escaping the big fish
struct Level3 {
	Level3();
	~Level3();
	
	/**
	 * Reuse wall stuff from level1
	 */
	//a rock wall across the whole corridor. spitting enough rocks into it breaks it
	struct Wall {
		float x = 0.0f;
		int hits_left = 0;
		StaticBox2D box;
		//seconds left of the shudder after a hit
		float shudder = 0.0f;
	};

	Wall heart_wall;
	bool wall_broke;

	struct Events {
		bool hit = false;
		//a spat rock knocked against something but not on its crack
		bool missed = false;
		bool wall_broke = false;
		//play impact sounds at the last collision
		glm::vec2 at = glm::vec2(0.0f);
	} events;

	struct Target {
		std::vector< glm::vec4 > parts;
		std::vector< glm::vec2 > cracks;
		glm::vec2 texel_size = glm::vec2(0.0f);
		glm::vec2 entry = glm::vec2(1.0f, 0.5f);
	};

	//chips knocked off by hits (copied from level1)
	struct Particle {
		glm::vec2 position = glm::vec2(0.0f);
		glm::vec2 velocity = glm::vec2(0.0f);
		float size = 0.0f;
		float angle = 0.0f;
		float spin = 0.0f;
		float life = 0.0f;
		float max_life = 0.0f;
		//how fast it falls
		float gravity = 0.0f;
	};
	std::vector< Particle > particles;
	//throw chips away from an impact
	void throw_chips(glm::vec2 const &at, glm::vec2 const &away, int count);

	Target wall_targets[1];
	SpriteTexture wall_textures[1];

	glm::vec2 bounds_min = glm::vec2(0.0f);
	glm::vec2 bounds_max = glm::vec2(0.0f);
	std::vector< float > hit_cooldown;

	std::optional<size_t> setup(UnderwaterPhysics &physics, Camera2D &camera, size_t player_body, 
		std::optional<Body2D> const &belly_contents);
	void update(float elapsed, UnderwaterPhysics const &physics, size_t player_body);
	glm::vec3 prepare_water(Water::Look &look, UnderwaterPhysics const &physics, size_t player_body,
		std::optional<size_t> carried_body) const;
	void draw(DrawSprites const &sprites, glm::mat4 const &world_to_clip, UnderwaterPhysics const &physics) const;
	void draw_overlay(DrawSprites const &sprites, glm::mat4 const &world_to_clip,
		glm::vec2 const &view_center, glm::vec2 const &view_size) const;
	bool exit_reached() const { return escaped; }

	Target load_target(std::string const &filename);
	int wall_stage(Wall const &wall) const;
	void update_obstacles(UnderwaterPhysics &physics, float elapsed);
	float before_physics(UnderwaterPhysics &physics, float elapsed);
	StaticBox2D world_box(glm::vec4 const &part, glm::vec2 const &center, glm::vec2 const &size, float angle);
	void stop_sounds(float fade);

private:
	static constexpr float level_length = 60.0f;
	static constexpr float corridor_height = 20.0f;
	static constexpr float scene_brightness = 1.0f;
	//entrance distance from the left wall
	static constexpr float entrance_distance = 6.0f;
	//same exit placement as level 1
	static constexpr float exit_width = 6.0f;
	static constexpr float exit_shift = 2.0f;
	static constexpr float exit_glow = 2.4f;

	static constexpr float fade_in_time = 1.5f;
	static constexpr float fade_out_time = 1.5f;
	//text fades in after the screen is black
	static constexpr float text_fade_time = 1.0f;
	static constexpr float text_height = 2.0f;

	SpriteTexture exit_texture;
	SpriteTexture fade_texture;
	SpriteTexture chip_texture;
	StaticBox2D exit_box{};
	float clock = 0.0f;
	float end_time = 0.0f; //seconds since reaching the exit
	bool escaped = false;
	// Jellyfish stuff copied from level2
	glm::vec2 jelly_position(Body2D const &jelly) const;
	static constexpr float jelly_glow = 1.2f;
	static constexpr float jelly_glow_pulse = 0.12f;
	std::optional<size_t> jelly_body;
	std::optional<SpriteTexture> jellyfish_texture;

	std::vector<std::shared_ptr<Sound::PlayingSample>> effects;
	std::shared_ptr<Sound::PlayingSample> ambient;
	std::shared_ptr<Sound::PlayingSample> presence;
	std::shared_ptr<Sound::PlayingSample> heartbeat;
	//impact sound settings copied from level1
	static constexpr float rumble_reach = 15.0f;
	static constexpr float rock_reach = 10.0f;
	static constexpr float rock_miss_volume = 0.5f;
};
