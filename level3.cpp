#include "level3.hpp"

#include "data_path.hpp"
#include "load_save_png.hpp"
#include "DrawLines.hpp"
#include "Load.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <random>
#include <string>

// ================== Sound Sample Loading ================== (copied from level1.cpp)
static Load<Sound::Sample> rumble_sound(LoadTagDefault, []() -> Sound::Sample const * {
	return new Sound::Sample(data_path("modified_rumble.opus"));
});

static Load<Sound::Sample> rock_hit_sound(LoadTagDefault, []() -> Sound::Sample const * {
	return new Sound::Sample(data_path("modified_rock_hit.opus"));
});

static Load<Sound::Sample> ambient_sound(LoadTagDefault, []() -> Sound::Sample const * {
	return new Sound::Sample(data_path("ambient_deep.opus"));
});

static Load<Sound::Sample> presence_sound(LoadTagDefault, []() -> Sound::Sample const * {
	return new Sound::Sample(data_path("big_fish_presence.opus"));
});

static Load<Sound::Sample> heartbeat_sound(LoadTagDefault, []() -> Sound::Sample const * {
	return new Sound::Sample(data_path("fish_heartbeat.opus"));
});

// ================== Game Constants ================== (copied from leve1.cpp)
//how thick the walls are, and where the wall art sits across its png, as fractions of the png width
static constexpr float WallThickness = 3.0f;
static constexpr float WallArtLeft = 0.28f;
static constexpr float WallArtRight = 0.84f;
static constexpr int WallHits = 3;
static constexpr float Leeway = 0.8f;
static constexpr glm::vec2 WallCrackHalfSize = glm::vec2(0.3f, 0.9f);
static constexpr float WallCrackHitboxScale = 1.4f;
static constexpr float RockHitSpeed = 5.0f;
static constexpr float ShudderTime = 0.25f;
static constexpr float ShudderSize = 0.15f;
static constexpr float HitCooldown = 0.3f;
//chips knocked off by impacts (copied from level1.cpp)
static constexpr int HitChips = 8;
//a hit off the crack only knocks off a couple of chips
static constexpr int MissChips = 2;
static constexpr int BreakChips = 24;
//particles slow down in the water at this rate per second
static constexpr float WaterDrag = 2.0f;

static std::mt19937 rng{std::random_device{}()};
//based on https://en.cppreference.com/w/cpp/numeric/random/uniform_real_distribution
static float random_between(float low, float high) {
	return std::uniform_real_distribution< float >(low, high)(rng);
}

//build collision boxes and crack hit locations from the wall or pillar image
Level3::Target Level3::load_target(std::string const &filename) {
	glm::uvec2 size;
	std::vector< glm::u8vec4 > pixels;
	load_png(filename, &size, &pixels, UpperLeftOrigin);
	Level3::Target target;
	target.texel_size = 1.0f / glm::vec2(size);
	constexpr unsigned strips = 16;
	for (unsigned strip = 0; strip < strips; ++strip) {
		glm::vec4 part(1.0f, 0.0f, 1.0f, 0.0f);
		for (unsigned y = strip * size.y / strips; y < (strip + 1) * size.y / strips; ++y) {
			for (unsigned x = 0; x < size.x; ++x) {
				glm::u8vec4 const &pixel = pixels[size_t(y) * size.x + x];
				if (pixel.a < 128) continue;
				part.x = std::min(part.x, float(x) / float(size.x));
				part.y = std::max(part.y, float(x + 1) / float(size.x));
				part.z = std::min(part.z, float(y) / float(size.y));
				part.w = std::max(part.w, float(y + 1) / float(size.y));
				//the crack paint is gray against the black rock
				if (std::max(pixel.r, std::max(pixel.g, pixel.b)) >= 96) {
					target.cracks.emplace_back((float(x) + 0.5f) / float(size.x), (float(y) + 0.5f) / float(size.y));
					if (target.cracks.back().x < target.entry.x) target.entry = target.cracks.back();
				}
			}
		}
		if (part.x < part.y) target.parts.push_back(part);
	}
	return target;
}

Level3::Level3()
	: wall_textures{SpriteTexture(data_path("level3/heart_wall.png"))},
	exit_texture(data_path("level1/exit.png")),
	  fade_texture(glm::u8vec4(255)),
	  chip_texture(data_path("small_rock.png")) {
	wall_targets[0] = load_target(data_path("level3/heart_wall.png"));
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
	
	bounds_min = physics.bounds_min;
	bounds_max = physics.bounds_max;
	/**
	 * Set up one wall with fish's heart to break
	 */
	auto place_wall = [&](Wall &wall, float x, int hits) {
		wall.x = x;
		wall.hits_left = hits;
		wall.box = StaticBox2D{glm::vec2(x - 0.5f * WallThickness, bounds_min.y), glm::vec2(x + 0.5f * WallThickness, bounds_max.y)};
	};

	place_wall(heart_wall, bounds_max.x - 12.0f, WallHits);

	//one floating rock per hit, stacked in a column in front of the wall (same size as level1's rocks)
	//placed relative to the wall so moving the wall keeps them in reach
	for (float y : {-5.0f, 0.0f, 5.0f}) {
		physics.bodies.push_back({.position = glm::vec2(heart_wall.x - 8.0f, y), .radius = 0.35f});
	}
	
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
	if (!jelly_body) {
		jelly_body = physics.bodies.size();
		physics.bodies.push_back({.position = physics.bodies[player_body].position + glm::vec2(0.0f, 2.0f),
			.radius = 0.5f, .drag = 3.0f, .current_scale = 0.0f, .kind = Body2D::Jelly});
		jellyfish_texture.emplace(data_path("jellyfish.png"));
	}
	ambient = Sound::loop(*ambient_sound, 0.0f);
	ambient->set_volume(0.45f, fade_in_time);
	presence = Sound::loop(*presence_sound, 0.0f);
	presence->set_volume(0.12f, fade_in_time);
	heartbeat = Sound::loop(*heartbeat_sound, 0.0f);
	return carried_body;
}

Level3::~Level3() {
	stop_sounds(0.0f);
}

void Level3::stop_sounds(float fade) {
	if (ambient) ambient->stop(fade);
	if (presence) presence->stop(fade);
	if (heartbeat) heartbeat->stop(fade);
	for (std::shared_ptr<Sound::PlayingSample> const &effect : effects) {
		effect->stop(fade);
	}
	effects.clear();
}

int Level3::wall_stage(Wall const &wall) const {
	//only one heart wall image, so every damage stage uses it
	return std::clamp(WallHits - wall.hits_left, 0, int(std::size(wall_textures)) - 1);
}

static glm::vec2 world_point(glm::vec2 const &point, glm::vec2 const &center, glm::vec2 const &size, float angle) {
	glm::vec2 offset = size * glm::vec2(point.x - 0.5f, 0.5f - point.y);
	float co = std::cos(angle);
	float si = std::sin(angle);
	return center + glm::vec2(co * offset.x - si * offset.y, si * offset.x + co * offset.y);
}

StaticBox2D Level3::world_box(glm::vec4 const &part, glm::vec2 const &center, glm::vec2 const &size, float angle) {
	glm::vec2 middle = world_point(glm::vec2(0.5f * (part.x + part.y), 0.5f * (part.z + part.w)), center, size, angle);
	glm::vec2 half = 0.5f * glm::abs(size) * glm::vec2(part.y - part.x, part.w - part.z);
	float co = std::abs(std::cos(angle));
	float si = std::abs(std::sin(angle));
	glm::vec2 extent(co * half.x + si * half.y, si * half.x + co * half.y);
	return StaticBox2D{middle - extent, middle + extent};
}

void Level3::update_obstacles(UnderwaterPhysics &physics, float elapsed){
	events = Events();
	float height = bounds_max.y - bounds_min.y;
	float png_width = WallThickness / (WallArtRight - WallArtLeft);
	float art_middle = 0.5f * (WallArtLeft + WallArtRight);
	auto wall_center = [&](Wall const &wall) {
		return glm::vec2(wall.x - (art_middle - 0.5f) * png_width, 0.5f * (bounds_min.y + bounds_max.y));
	};

	
	heart_wall.shudder = std::max(0.0f, heart_wall.shudder - elapsed);
	for (Particle &particle : particles) {
		particle.velocity.y -= particle.gravity * elapsed;
		//exponential drag, the same way UnderwaterPhysics::step slows bodies
		particle.velocity *= std::exp(-WaterDrag * elapsed);
		particle.position += particle.velocity * elapsed;
		particle.angle += particle.spin * elapsed;
		particle.life -= elapsed;
	}
	//based on https://en.cppreference.com/w/cpp/algorithm/remove
	particles.erase(std::remove_if(particles.begin(), particles.end(), [](Particle const &particle) { return particle.life <= 0.0f; }), particles.end());

	hit_cooldown.resize(physics.bodies.size(), 0.0f);
	for (float &cooldown : hit_cooldown) cooldown = std::max(0.0f, cooldown - elapsed);

	for (size_t i = 0; i < hit_cooldown.size(); ++i) {
		//copy the body because a pillar hit appends stones and can reallocate the list
		Body2D body = physics.bodies[i];
		if (!body.active || body.kind != Body2D::Rock || !body.player_spat || hit_cooldown[i] > 0.0f || glm::length(body.velocity) < RockHitSpeed) continue;

		bool hit = false;
		bool missed = false;
		//chips fly back the way the rock came from
		glm::vec2 away = -glm::normalize(body.velocity);
		//damage the target when the impact is close enough to its painted crack
		auto strikes = [&](Target const &target, glm::vec2 const &center, glm::vec2 const &size, float angle, bool entry_only) {
			float first = std::numeric_limits<float>::infinity();
			glm::vec2 contact(0.0f);
			for (glm::vec4 const &part : target.parts) {
				glm::vec2 at;
				float when = hit_time(body, world_box(part, center, size, angle), std::min(elapsed, 0.1f), &at);
				if (when < first) { first = when; contact = at; }
			}
			if (!std::isfinite(first)) return false;
			physics.bodies[i].player_spat = false;
			events.at = contact;
			float reach = body.radius + Leeway + 0.5f * glm::length(target.texel_size * size);
			glm::vec2 offset = contact - center;
			float co = std::cos(angle);
			float si = std::sin(angle);
			glm::vec2 local_contact(co * offset.x + si * offset.y, -si * offset.x + co * offset.y);
			bool cracked = false;
			if (entry_only) {
				//aim at the point where the crack reaches the wall's left edge
				glm::vec2 delta = glm::abs(size * glm::vec2(target.entry.x - 0.5f, 0.5f - target.entry.y) - local_contact);
				glm::vec2 const tolerance = WallCrackHitboxScale * (WallCrackHalfSize + glm::vec2(reach));
				cracked = delta.x <= tolerance.x && delta.y <= tolerance.y;
			}
			if (!cracked) {
				throw_chips(contact, away, MissChips);
				missed = true;
				return false;
			}
			throw_chips(contact, away, HitChips);
			physics.bodies[i].active = false;
			return true;
		};
		
		if (heart_wall.hits_left > 0 && strikes(wall_targets[wall_stage(heart_wall)], wall_center(heart_wall), glm::vec2(png_width, height), 0.0f, true)) {
			hit = true;
			heart_wall.hits_left -= 1;
			heart_wall.shudder = ShudderTime;
			if (heartbeat && heart_wall.hits_left == 0) {
				heartbeat->stop(0.15f);
				heartbeat.reset();
			}
			if (heart_wall.hits_left == 0) {
				events.wall_broke = true;
				for (int c = 0; c < BreakChips; ++c) {
					throw_chips(glm::vec2(heart_wall.x, random_between(heart_wall.box.min.y, heart_wall.box.max.y)), away, 1);
				}
			}
		}
		
		if (hit) events.hit = true;
		if (missed) events.missed = true;
		if (hit || missed) hit_cooldown[i] = HitCooldown;
	}

	physics.obstacles.clear();
	auto add_target = [&](Target const &target, glm::vec2 const &center, glm::vec2 const &size, float angle, size_t shadow_parts) {
		for (size_t group = 0; group < shadow_parts; ++group) {
			StaticBox2D shadow{glm::vec2(std::numeric_limits<float>::infinity()), glm::vec2(-std::numeric_limits<float>::infinity())};
			for (size_t i = group * target.parts.size() / shadow_parts; i < (group + 1) * target.parts.size() / shadow_parts; ++i) {
				StaticBox2D box = world_box(target.parts[i], center, size, angle);
				physics.obstacles.push_back(box);
				shadow.min = glm::min(shadow.min, box.min);
				shadow.max = glm::max(shadow.max, box.max);
			}
		}
	};
	
	if (heart_wall.hits_left > 0) add_target(wall_targets[wall_stage(heart_wall)], wall_center(heart_wall), glm::vec2(png_width, height), 0.0f, 1);
	
	
}

float Level3::before_physics(UnderwaterPhysics &physics, float elapsed) {
	effects.erase(std::remove_if(effects.begin(), effects.end(), [](std::shared_ptr<Sound::PlayingSample> const &effect) {
		return effect.use_count() == 1;
	}), effects.end());
	float hit_stop = 0.0f;
	update_obstacles(physics, elapsed);
	{ //freeze briefly when a spat rock lands, longer when something breaks
		constexpr float hit_pause_time = 0.06f;
		constexpr float break_pause_time = 0.12f;
		if (events.hit) hit_stop = hit_pause_time;
		if (events.wall_broke) hit_stop = break_pause_time;
	}
	{ //every impact is heard from where it happened
		glm::vec3 at = glm::vec3(events.at, 0.0f);
		if (events.missed) {
			effects.push_back(Sound::play_3D(*rock_hit_sound, rock_miss_volume, at, rock_reach));
		}
		if (events.hit) {
			effects.push_back(Sound::play_3D(*rock_hit_sound, 1.0f, at, rock_reach));
		}
		if (events.wall_broke) {
			effects.push_back(Sound::play_3D(*rumble_sound, 1.0f, at, rumble_reach));
		}
	}

	return hit_stop;
}

void Level3::update(float elapsed, UnderwaterPhysics const &physics, size_t player_body) {
	clock += elapsed;
	if (escaped) {
		end_time += elapsed;
		return;
	}

	//touching the exit starts the ending
	Body2D const &player = physics.bodies[player_body];
	if (heartbeat) {
		//follow the player's approach rather than the camera's dead zone
		glm::vec2 offset = glm::vec2(heart_wall.x, 0.0f) - player.position;
		float approach = 1.0f - glm::smoothstep(4.0f, 32.0f, glm::length(offset));
		float volume = glm::mix(0.06f, 0.55f + 0.05f * float(WallHits - heart_wall.hits_left), approach);
		heartbeat->set_volume(volume * std::min(1.0f, clock / fade_in_time), 0.15f);
		heartbeat->set_pan(0.25f * glm::clamp(offset.x / 16.0f, -1.0f, 1.0f) * (1.0f - approach), 0.15f);
	}
	const glm::vec2 offset = player.position - glm::clamp(player.position, exit_box.min, exit_box.max);
	if (player.active && heart_wall.hits_left == 0 && glm::dot(offset, offset) <= player.radius * player.radius) {
		escaped = true;
		stop_sounds(fade_out_time);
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

void Level3::throw_chips(glm::vec2 const &at, glm::vec2 const &away, int count) {
	for (int c = 0; c < count; ++c) {
		float turn = random_between(-0.9f, 0.9f);
		//based on https://en.wikipedia.org/wiki/Rotation_matrix
		glm::vec2 direction = glm::vec2(std::cos(turn) * away.x - std::sin(turn) * away.y, std::sin(turn) * away.x + std::cos(turn) * away.y);
		Particle particle;
		particle.position = at;
		particle.velocity = direction * random_between(3.0f, 8.0f);
		particle.size = random_between(0.08f, 0.25f);
		particle.spin = random_between(-8.0f, 8.0f);
		particle.max_life = particle.life = random_between(0.6f, 1.1f);
		particle.gravity = 6.0f;
		particles.push_back(particle);
	}
}

//fade out the sideways shake after an impact (copied from level1.cpp)
static float shudder_offset(float shudder) {
	return ShudderSize * (shudder / ShudderTime) * std::sin(shudder * 90.0f);
}

void Level3::draw(DrawSprites const &sprites, glm::mat4 const &world_to_clip, UnderwaterPhysics const &physics) const {
	sprites.draw(exit_texture, world_to_clip, 0.5f * (exit_box.min + exit_box.max), exit_box.max - exit_box.min);

	//the wall png is wider than its art, so it is shifted to put the art on the wall's box
	float png_width = WallThickness / (WallArtRight - WallArtLeft);
	float art_middle = 0.5f * (WallArtLeft + WallArtRight);

	float height = bounds_max.y - bounds_min.y;
	float middle_y = 0.5f * (bounds_min.y + bounds_max.y);
	if (heart_wall.hits_left > 0) {
		glm::vec2 center = glm::vec2(heart_wall.x - (art_middle - 0.5f) * png_width + shudder_offset(heart_wall.shudder), middle_y);
		SpriteTexture const &texture = wall_textures[wall_stage(heart_wall)];
		float top_v = 0.999f;
		float bottom_v = 0.001f;
		//extend only the silhouette, without stretching
		sprites.draw(texture, world_to_clip, glm::vec2(center.x, bounds_max.y + 16.0f),
			glm::vec2(png_width, 32.0f), 0.0f, false, glm::u8vec4(0, 0, 0, 255), 0.0f, DrawSprites::Surface,
			glm::vec4(0.0f, top_v, 1.0f, top_v));
		sprites.draw(texture, world_to_clip, glm::vec2(center.x, bounds_min.y - 16.0f),
			glm::vec2(png_width, 32.0f), 0.0f, false, glm::u8vec4(0, 0, 0, 255), 0.0f, DrawSprites::Surface,
			glm::vec4(0.0f, bottom_v, 1.0f, bottom_v));
		sprites.draw(texture, world_to_clip, center, glm::vec2(png_width, height), 0.0f, false, glm::u8vec4(255), 0.0f, DrawSprites::Surface);
	}

	for (Particle const &particle : particles) {
		//fade out over the last part of their life
		float alpha = std::min(1.0f, 2.0f * particle.life / particle.max_life);
		sprites.draw(chip_texture, world_to_clip, particle.position, glm::vec2(particle.size), particle.angle, false,
			glm::u8vec4(0xc0, 0xc0, 0xc0, uint8_t(255.0f * alpha)));
	}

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
