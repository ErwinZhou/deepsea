#include "Level2Puzzle.hpp"
#include "data_path.hpp"
#include "Load.hpp"
#include "Sound.hpp"
#include <algorithm>
#include <cmath>

static constexpr float diagonal_pipe_lip = 0.66f;
static constexpr float big_pipe_lip = 0.43f;

static constexpr float ClamWarningTime = 0.8f;
static constexpr float ClamCloseDistance = 3.0f;
static constexpr float ClamOpenDistance = 5.0f;
static constexpr float PipeAngle = -0.7853982f;

static Load<Sound::Sample> capture_sound(LoadTagDefault, []() -> Sound::Sample const * {
	return new Sound::Sample(data_path("modified_chomp.opus"));
});
static Load<Sound::Sample> chest_sound(LoadTagDefault, []() -> Sound::Sample const * {
	return new Sound::Sample(data_path("chest_open.opus"));
});
static Load<Sound::Sample> scanner_sound(LoadTagDefault, []() -> Sound::Sample const * {
	return new Sound::Sample(data_path("keycard_scan.opus"));
});

Level2Puzzle::Level2Puzzle()
	: pipe_texture(data_path("level2/pipe.png")), pearl_texture(data_path("level2/pearl.png")),
	  clam_open_texture(data_path("level2/shell_open.png")), clam_closed_texture(data_path("level2/shell_closed.png")),
	  coral_texture(data_path("coral.png")), trash_texture(data_path("level2/metal_trash.png")),
	  chest_texture(data_path("level2/chest.png")), keycard_texture(data_path("level2/keycard.png")),
	  big_pipe_texture(data_path("level2/big_pipe.png")), gear_texture(data_path("level2/gear_trash.png")),
	  sheet_texture(data_path("level2/sheet_trash.png")), scanner_locked_texture(data_path("level2/key_scanner_locked.png")),
	  scanner_unlocked_texture(data_path("level2/key_scanner_unlocked.png")) {
}

void Level2Puzzle::setup(UnderwaterPhysics &physics, glm::vec2 const &clam_position,
	glm::vec2 const &chest_position, glm::vec2 const &machine_position, size_t key_index, float pit_depth, size_t ground_start) {
	// only the sea floor and pit support settled trash
	ground_begin = ground_start;
	ground_end = pit_depth > 0.0f ? physics.obstacles.size() : ground_start;

	float floor = clam_position.y - 0.5f * clam_height;
	clam_center = clam_position;
	chest_center = chest_position;
	scanner_center = machine_position;
	key_body = key_index;
	chest = {chest_center + chest_height * glm::vec2(-0.42f, -0.38f), chest_center + chest_height * glm::vec2(0.42f, 0.3f)};
	scanner = {glm::vec2(scanner_center.x - 0.26f * scanner_height, floor), scanner_center + scanner_height * glm::vec2(0.27f, 0.48f)};
	physics.obstacles.push_back(chest);
	physics.obstacles.push_back(scanner);
	//only the lower shell is solid; the open mouth must be reachable
	physics.obstacles.push_back({clam_center + clam_height * glm::vec2(-0.41f, -0.5f),
		clam_center + clam_height * glm::vec2(0.41f, -0.34f)});
	if (pit_depth > 0.0f) {
		tentacles.setup(glm::vec2(chest_center.x, floor - pit_depth), chest_center + glm::vec2(0.0f, 5.0f),
			glm::vec2(22.0f, chest_center.y - (floor - pit_depth) + 12.0f), 6.0f, 0.45f);
	} else {
		tentacles.setup(glm::vec2(chest_center.x, floor - 0.1f));
	}
	pipe_body = physics.bodies.size();
	physics.bodies.push_back({.position = clam_center + glm::vec2(-8.0f, 0.0f),
		.radius = 0.8f, .current_scale = 0.0f, .kind = Body2D::Pipe});
	pearl_body = physics.bodies.size();
	physics.bodies.push_back({.position = clam_center + clam_height * glm::vec2(0.0f, -0.17f),
		.radius = 0.55f, .current_scale = 0.0f, .active = false, .kind = Body2D::Pearl});
	card_body = physics.bodies.size();
	physics.bodies.push_back({.position = chest_center + glm::vec2(0.0f, 0.66f * chest_height),
		.radius = 0.46f, .current_scale = 0.0f, .active = false, .kind = Body2D::Keycard});
	coral_positions[0] = pit_depth > 0.0f ? chest_center + glm::vec2(-5.0f, -2.4f) : glm::vec2(chest_center.x - 7.0f, floor + 0.7f);
	coral_count = pit_depth > 0.0f ? 4 : 1;
	coral_positions[1] = glm::vec2(chest_center.x - 12.5f, floor - 15.0f);
	coral_positions[2] = glm::vec2(chest_center.x + 12.5f, chest_center.y + 8.0f);
	coral_positions[3] = glm::vec2(chest_center.x - 13.0f, floor + 3.0f);

	if (pit_depth == 0.0f) {
		for (const float offset : {-12.0f, -6.0f, 9.0f}) {
			const glm::vec2 mouth(scanner_center.x + offset, floor + 22.0f);
			const float size = (physics.bounds_max.y + 3.5f - mouth.y) / (2.0f * diagonal_pipe_lip);
			ceiling_pipes.push_back({mouth, {0.0f, -1.0f}, glm::vec2(size), 0.0f, false});
		}
	}
	//keep the body list fixed while the puzzle is running
	for (size_t &index : trash_bodies) {
		index = physics.bodies.size();
		physics.bodies.push_back({.radius = 0.55f, .drag = 1.2f, .current_scale = 0.0f,
			.active = false, .kind = Body2D::Trash});
	}
}

void Level2Puzzle::decorate(UnderwaterPhysics const &physics, std::mt19937 random, glm::vec2 tunnel_edges,
	glm::vec2 door_center, std::array<StaticBox2D, 3> const &roofs) {
	constexpr glm::vec2 pipe_spacing(21.0f, 32.0f);
	constexpr glm::vec2 scrap_spacing(11.0f, 18.0f);
	constexpr glm::vec2 scrap_sizes(1.8f, 4.0f);

	constexpr float max_angle = 60.0f;
	constexpr float mouth_spacing = 14.0f;
	const float floor = scanner.min.y;
	const auto roof_at = [&](float x) {
		for (const StaticBox2D &roof : roofs) {
			if (x >= roof.min.x && x <= roof.max.x) {
				return roof.min.y;
			}
		}
		return physics.bounds_max.y;
	};

	const auto between = [&random](float low, float high) {
		return std::uniform_real_distribution<float>(low, high)(random);
	};

	// hang the largest pipe above the octopus
	trash_launch_speed = 9.0f;
	ceiling_pipes.clear();
	ceiling_pipes.push_back({{chest_center.x, roof_at(chest_center.x) - large_pipe_drop}, {0.0f, -1.0f}, large_pipe_size, 0.0f, true});
	// the machine always has a visible outlet, even if the random pipes miss this room
	const glm::vec2 outlet(scanner_center.x + 8.0f, roof_at(scanner_center.x + 8.0f) - 8.0f);
	const float outlet_size = 11.5f / (2.0f * diagonal_pipe_lip);
	ceiling_pipes.push_back({outlet, {0.0f, -1.0f}, glm::vec2(outlet_size), 0.0f, false});

	for (float x = physics.bounds_min.x + 10.0f; x < physics.bounds_max.x - 6.0f; x += between(pipe_spacing.x, pipe_spacing.y)) {
		// add angles to each pipe and bury its upper end, [-60, 60]
		const float angle = glm::radians(between(-max_angle, max_angle));
		const glm::vec2 direction(std::sin(angle), -std::cos(angle));
		const float length = between(pipe_lengths.x, pipe_lengths.y);
		const glm::vec2 top(x, roof_at(x) + 3.5f);
		const glm::vec2 mouth = top + length * direction;

		// leave room for the cave
		const float left = std::min(x, mouth.x) - 2.5f;
		const float right = std::max(x, mouth.x) + 2.5f;
		if ((left <= tunnel_edges.y && right >= tunnel_edges.x) ||
			(left <= chest_center.x + 11.0f && right >= chest_center.x - 11.0f) ||
			(left <= door_center.x + 10.0f && right >= clam_center.x - 8.0f) ||
			mouth.y + 1.0f >= roof_at(mouth.x) || left < physics.bounds_min.x || right > physics.bounds_max.x) {
			continue;
		}

		//keep the ceiling pipes apart
		bool crowded = false;
		for (const CeilingPipe &other : ceiling_pipes) {
			if (std::abs(other.mouth.x - mouth.x) < mouth_spacing) {
				crowded = true;
			}
		}
		if (!crowded) {
			ceiling_pipes.push_back({mouth, direction, glm::vec2(length / (2.0f * diagonal_pipe_lip)), angle, false});
		}
	}

	// scatter trash but not on puzzles
	floor_trash.clear();
	for (float x = physics.bounds_min.x + 5.0f; x < physics.bounds_max.x - 4.0f; x += between(scrap_spacing.x, scrap_spacing.y)) {
		const float size = between(scrap_sizes.x, scrap_sizes.y);
		if (std::abs(x - clam_center.x) < 8.0f || std::abs(x - chest_center.x) < 13.0f ||
			std::abs(x - scanner_center.x) < 7.0f || std::abs(x - door_center.x) < 10.0f) {
			continue;
		}

		const glm::vec2 position(x, floor + 0.32f * size);
		floor_trash.push_back({position, size, between(-0.55f, 0.55f),
			std::uniform_int_distribution<unsigned>(0, 2)(random)});
	}

	// keep choosing sizes from the same sequence
	trash_random = random;
}

void Level2Puzzle::draw_decorations(DrawSprites const &sprites, glm::mat4 const &world_to_clip) const {
	// align each opening with its falling trash
	for (const CeilingPipe &pipe : ceiling_pipes) {
		const float lip = pipe.large ? big_pipe_lip * pipe.size.y : diagonal_pipe_lip * pipe.size.x;
		const glm::vec2 center = pipe.mouth - lip * pipe.direction;
		sprites.draw(pipe.large ? big_pipe_texture : pipe_texture, world_to_clip, center, pipe.size,
			pipe.angle + (pipe.large ? 0.0f : PipeAngle), false, glm::u8vec4(255), 0.0f,
			pipe.large ? DrawSprites::Pillar : DrawSprites::LightOnly);
	}

	// keep loose trash behind the swimming fish
	const SpriteTexture *shapes[] = {&trash_texture, &gear_texture, &sheet_texture};
	for (const FloorTrash &piece : floor_trash) {
		sprites.draw(*shapes[piece.shape], world_to_clip, piece.position, glm::vec2(piece.size), piece.angle,
			false, glm::u8vec4(255), 0.0f, DrawSprites::LightOnly);
	}
}

void Level2Puzzle::check_puzzle_hits(UnderwaterPhysics &physics, bool pit_open, Checkpoint *progress) {
	auto hits = [](Body2D const &body, StaticBox2D const &target) {
		if (!body.active || !body.player_spat) return false;
		glm::vec2 offset = body.position - glm::clamp(body.position, target.min, target.max);
		glm::vec2 contact;
		return glm::dot(offset, offset) <= body.radius * body.radius ||
			std::isfinite(hit_time(body, target, float(UnderwaterPhysics::fixed_step), &contact));
	};
	Body2D &pipe = physics.bodies[pipe_body];
	Body2D &pearl = physics.bodies[pearl_body];
	Body2D &card = physics.bodies[card_body];
	Body2D &key = physics.bodies[key_body];
	//a pipe hitting either shell props it open, even during a snap
	StaticBox2D shell{clam_center + clam_height * glm::vec2(-0.47f, -0.5f),
		clam_center + clam_height * glm::vec2(0.47f, 0.43f)};
	//either end of the pipe can hit the shell
	shell.min.x -= pipe.half_segment;
	shell.max.x += pipe.half_segment;
	if (!clam_wedged && hits(pipe, shell)) {
		pipe.active = false;
		pipe.player_spat = false;
		clam_wedged = true;
		clam_time = -1.0f;
		pearl.active = true;

		if (progress) {
			progress->finish_puzzle(Level2Checkpoint::Clam);
		}
	}

	// let the octopus grab the pearl
	if (pit_open && !tentacles_distracted && pearl.active && pearl.player_spat &&
		tentacles.touches(pearl.position, pearl.radius, clock)) {
		pearl.active = false;
		pearl.player_spat = false;
		tentacles_distracted = true;
		held_pearl = pearl.position;
		tentacles.distract(held_pearl);

		if (progress) {
			progress->puzzle_flags |= Checkpoint::pit_open;
			progress->finish_puzzle(Level2Checkpoint::Octopus);
		}
	}
	// take the key out alive before opening the chest
	const bool key_recovered = !progress || (progress->puzzle_flags & puzzle_flag(Level2Checkpoint::Tunnel)) != 0;
	if (!chest_open && tentacles_distracted && key_recovered && hits(key, chest)) {
		key.active = false;
		key.player_spat = false;
		chest_open = true;
		card.active = true;

		if (progress) {
			progress->finish_puzzle(Level2Checkpoint::Chest);
		}
		Sound::play_3D(*chest_sound, 0.3f, glm::vec3(chest_center, 0.0f), 18.0f);
	}
	if (machine_time < 0.0f && hits(card, scanner)) {
		card.active = false;
		card.player_spat = false;
		machine_time = 0.0f;

		if (progress) {
			progress->finish_puzzle(Level2Checkpoint::Machine);
		}
		Sound::play_3D(*scanner_sound, 0.3f, glm::vec3(scanner_center, 0.0f), 18.0f);
	}
	for (size_t index : trash_bodies) {
		Body2D &trash = physics.bodies[index];
		if (trash.active && !trash.player_spat) trash.add_force(glm::vec2(0.0f, -6.0f));
	}
}

void Level2Puzzle::update(float elapsed, UnderwaterPhysics &physics, size_t player_body,
	Camera2D const &camera, bool guard_active) {
	clock += elapsed;
	Body2D &fish = physics.bodies[player_body];
	StaticBox2D mouth{clam_center + clam_height * glm::vec2(-0.36f, -0.27f),
		clam_center + clam_height * glm::vec2(0.36f, 0.0f)};
	float distance = glm::distance(fish.position, glm::clamp(fish.position, mouth.min, mouth.max)) - fish.radius;
	if (!clam_wedged) {
		if (clam_time < 0.0f && fish.active && distance <= ClamCloseDistance) clam_time = 0.0f;
		//leave a little space between closing and opening so it does not flicker at the edge
		if (distance >= ClamOpenDistance) clam_time = -1.0f;
		if (clam_time >= 0.0f) {
			clam_time = std::min(clam_time + elapsed, ClamWarningTime);
		}
	}
	if (clam_wedged) wedge_time += elapsed;
	//let the player see the chest and guarding arms before an attack can start
	glm::vec2 half_view = 0.5f * camera.view_size;
	bool in_view = chest_center.x > camera.center.x - half_view.x + 5.0f &&
		chest_center.x < camera.center.x + half_view.x - 5.0f;
	if (!tentacles_departed) {
		tentacles.update(elapsed, fish.position, fish.active && !chest_open && in_view && guard_active);
		tentacles.push_fish(fish, clock);

		if (tentacles.holding_fish()) hint_deaths.octopus = true; // remembered being killed by octopus so show hints next time
	}
	if (!fish.active && death_time == 0.0f) {
		Sound::play_3D(*capture_sound, 0.3f, glm::vec3(fish.position, 0.0f), 18.0f);
	}
	if (tentacles.holding_fish()) fish.position = tentacles.grip_position();
	if (machine_time >= 0.0f && fish.active && !tentacles_departed) {
		machine_time += elapsed;
		if (machine_time >= next_drop) {
			constexpr float drop_interval = 0.9f;
			next_drop = machine_time + drop_interval;
			drop_nearby_trash(physics, fish.position);
		}
	}
	if (!fish.active) death_time += elapsed;
}

void Level2Puzzle::drop_nearby_trash(UnderwaterPhysics &physics, glm::vec2 fish_position) {
	// use the distance to either side of the pipe
	constexpr float nearby_distance = 40.0f; // [-40, 40] -> surrounding of dropping zones
	for (size_t step = 0; step < ceiling_pipes.size(); ++step) {
		const size_t pipe_index = (next_pipe + step) % ceiling_pipes.size();
		const CeilingPipe &pipe = ceiling_pipes[pipe_index];
		if (pipe.large && large_trash_dropped) continue;

		if (std::abs(fish_position.x - pipe.mouth.x) > nearby_distance) {
			continue;
		}

		for (size_t index : trash_bodies) {
			Body2D &trash = physics.bodies[index];
			const bool unused = drops_spawned < trash_bodies.size() && index == trash_bodies[drops_spawned];
			// never an item the player has swallowed
			const bool settled = drops_spawned >= trash_bodies.size() && trash.active &&
				std::abs(trash.velocity.y) < 1.0f && (trash.position.y < physics.bounds_min.y + trash.radius + 0.05f ||
				std::any_of(physics.obstacles.begin() + ground_begin, physics.obstacles.begin() + ground_end, [&](const StaticBox2D &part) {
					const float gap = trash.position.y - part.max.y;
					return trash.position.x >= part.min.x && trash.position.x <= part.max.x &&
						gap >= 0.0f && gap < trash.radius + 0.05f;
				}));
			if (!unused && !settled) {
				continue;
			}

			//launch along the pipe before gravity takes over
			if (pipe.large) large_trash_dropped = true;
			trash.radius = pipe.large ? big_gear_radius : std::uniform_real_distribution<float>(0.4f, 0.95f)(trash_random);
			trash.position = pipe.mouth + pipe.direction * trash.radius;
			trash.velocity = pipe.direction * trash_launch_speed;
			next_pipe = (pipe_index + 1) % ceiling_pipes.size();
			trash.force = glm::vec2(0.0f);
			trash.active = true;
			trash.player_spat = false;
			++drops_spawned;
			return;
		}

		// wait for a free piece of trash
		return;
	}
}

void Level2Puzzle::restore(UnderwaterPhysics &physics, Body2D &fish, Checkpoint const &entry,
	std::optional<size_t> carried) {
	using Point = Level2Checkpoint;

	// check which puzzles the player already solved
	const auto done = [&entry](Point point) {
		return (entry.puzzle_flags & puzzle_flag(point)) != 0;
	};

	// leave the pipe where it was used
	clam_wedged = done(Point::Clam);
	Body2D &pipe = physics.bodies[pipe_body];
	pipe.active = done(Point::Door) && !clam_wedged && carried != pipe_body;

	// leave the shell fully propped open
	if (clam_wedged) {
		wedge_time = 0.35f;
	}

	//restore the pearl only if it has not been used
	tentacles_distracted = done(Point::Octopus);
	physics.bodies[pearl_body].active = clam_wedged && !tentacles_distracted && carried != pearl_body;

	// put the pearl back in the arms
	if (tentacles_distracted) {
		held_pearl = chest_center + glm::vec2(-5.0f, 8.0f);
		tentacles.distract(held_pearl, true);
	}

	// the chest uses up the tunnel key
	chest_open = done(Point::Chest);
	physics.bodies[key_body].active = !chest_open && carried != key_body;
	physics.bodies[card_body].active = chest_open && !done(Point::Machine) && carried != card_body;

	// leave trash below the running machine
	if (done(Point::Machine)) {
		machine_time = 0.0f;

		// use another piece if one was swallowed
		drops_spawned = carried == trash_bodies.front() ? 1 : 0;
		Body2D &trash = physics.bodies[trash_bodies[drops_spawned]];
		trash.position = glm::vec2(scanner_center.x - 6.0f, scanner.min.y + trash.radius);
		trash.active = true;
		++drops_spawned;
	}

	//clear settled trash around the respawn point
	switch (entry.checkpoint) {
	case Point::Clam:
		fish.position = clam_center + glm::vec2(7.0f, 0.0f);
		break;

	case Point::Octopus:
		fish.position = chest_center + glm::vec2(-5.0f, 4.0f);
		break;

	case Point::Chest:
		fish.position = chest_center + glm::vec2(5.0f, 3.0f);
		break;

	case Point::Machine:
		fish.position = scanner_center - glm::vec2(5.0f, 0.0f);
		break;

	default:
		break;
	}

	// float unused rewards beside the final spawn
	if (done(Point::Tunnel) && physics.bodies[key_body].active) {
		physics.bodies[key_body].position = fish.position + key_spawn_offset;
	}
	if (pipe.active) {
		pipe.position = fish.position + pipe_spawn_offset;
	}
	if (physics.bodies[pearl_body].active) {
		physics.bodies[pearl_body].position = fish.position + pearl_or_card_spawn_offset;
	}
	if (physics.bodies[card_body].active) {
		physics.bodies[card_body].position = fish.position + pearl_or_card_spawn_offset;
	}
}

void Level2Puzzle::draw_backdrop(glm::mat4 const &world_to_clip) const {
	tentacles.draw_backdrop(world_to_clip);
}

bool Level2Puzzle::show_dead_fish() const {
	return tentacles.holding_fish() && death_time < capture_hold_time + death_fade_time;
}

void Level2Puzzle::add_lights(Water::Look &look, UnderwaterPhysics const &physics) const {
	for (unsigned i = 0; i < coral_count; ++i) {
		glm::vec2 outward = i == 0 ? glm::vec2(0.0f, 1.0f) : glm::vec2(i == 2 ? -1.0f : 1.0f, 0.0f);
		look.glows.emplace_back(coral_positions[i] + outward, i == 0 ? 1.6f : 0.8f);
	}
	const Body2D &pearl = physics.bodies[pearl_body];
	if (tentacles_distracted) {
		look.glows.emplace_back(held_pearl, 0.22f);
	} else if (pearl.active || (!clam_wedged && clam_time < ClamWarningTime)) {
		look.glows.emplace_back(pearl.position, 0.22f);
	}
	glm::vec2 center = 0.5f * (look.view_min + look.view_max);
	std::stable_sort(look.glows.begin(), look.glows.end(), [&](glm::vec3 const &a, glm::vec3 const &b) {
		return glm::distance(glm::vec2(a), center) < glm::distance(glm::vec2(b), center);
	});
	if (look.glows.size() > Water::max_glows) look.glows.resize(Water::max_glows);
}

void Level2Puzzle::draw(DrawSprites const &sprites, glm::mat4 const &world_to_clip, UnderwaterPhysics const &physics) const {
	for (unsigned i = 0; i < coral_count; ++i) {
		float angle = i == 0 ? 0.0f : glm::radians(i == 2 ? 90.0f : -90.0f);
		sprites.draw(coral_texture, world_to_clip, coral_positions[i], glm::vec2(2.3f),
			angle, false, glm::u8vec4(150, 150, 150, 255), 0.0f, DrawSprites::Emissive);
	}
	for (size_t i = 0; i < trash_bodies.size(); ++i) {
		Body2D const &trash = physics.bodies[trash_bodies[i]];
		if (trash.active) {
			// the saved radius also identifies the large gear
			const bool gear = trash.radius == big_gear_radius;
			const float size = trash.radius * (gear ? 2.2f : 2.9f);
			sprites.draw(gear ? gear_texture : trash_texture, world_to_clip, trash.position, glm::vec2(size),
				0.25f * std::sin(clock + float(i)), i % 2 != 0, glm::u8vec4(255), 0.0f, DrawSprites::LightOnly);
		}
	}
	bool closed = !clam_wedged && clam_time >= ClamWarningTime;
	float warning = !clam_wedged && clam_time >= 0.0f ? std::min(clam_time / ClamWarningTime, 1.0f) : 0.0f;
	float height = closed ? clam_height : clam_height - 0.6f * warning;
	if (clam_wedged) {
		//the upper shell settles onto the pipe while the lower shell stays put
		constexpr float seam = 0.46f;
		float settle = 0.2f * glm::smoothstep(0.0f, 0.35f, wedge_time);
		sprites.draw(clam_open_texture, world_to_clip, clam_center + glm::vec2(0.0f, 0.5f * seam * clam_height - settle),
			glm::vec2(clam_height, (1.0f - seam) * clam_height), 0.0f, false, glm::u8vec4(255), 0.0f, DrawSprites::Submerged,
			glm::vec4(0.0f, seam, 1.0f, 1.0f));
		sprites.draw(clam_open_texture, world_to_clip, clam_center + glm::vec2(0.0f, (seam - 1.0f) * 0.5f * clam_height),
			glm::vec2(clam_height, seam * clam_height), 0.0f, false, glm::u8vec4(255), 0.0f, DrawSprites::Submerged,
			glm::vec4(0.0f, 0.0f, 1.0f, seam));
	} else {
		sprites.draw(closed ? clam_closed_texture : clam_open_texture, world_to_clip,
			clam_center + glm::vec2(0.0f, 0.5f * (height - clam_height)), glm::vec2(clam_height, height),
			0.0f, false, glm::u8vec4(255), 0.0f, DrawSprites::Submerged);
	}
	Body2D const &pipe = physics.bodies[pipe_body];
	if (pipe.active || clam_wedged) {
		sprites.draw(pipe_texture, world_to_clip, clam_wedged ? clam_center + clam_height * glm::vec2(0.23f, -0.03f) : pipe.position,
			glm::vec2(pipe.half_segment > 0.0f ? door_pipe_size : pipe_height),
			clam_wedged || pipe.half_segment == 0.0f ? PipeAngle : glm::radians(45.0f), false, glm::u8vec4(255), 0.0f, DrawSprites::LightOnly);
		if (clam_wedged) {
			//the front lip hides the lower end of the prop between the shells
			constexpr float lip = 0.30f;
			sprites.draw(clam_open_texture, world_to_clip, clam_center + glm::vec2(0.0f, (lip - 1.0f) * 0.5f * clam_height),
				glm::vec2(clam_height, lip * clam_height), 0.0f, false, glm::u8vec4(255), 0.0f, DrawSprites::Submerged,
				glm::vec4(0.0f, 0.0f, 1.0f, lip));
		}
	}
	Body2D const &pearl = physics.bodies[pearl_body];
	if (pearl.active || (!clam_wedged && !closed)) {
		sprites.draw(pearl_texture, world_to_clip, pearl.position, glm::vec2(1.6f),
			0.0f, false, glm::u8vec4(255), 0.0f, DrawSprites::Submerged);
	}
	if (!tentacles_departed) tentacles.draw(world_to_clip, clock);
	if (chest_open) {
		//lift the lid using the top half of the chest art
		constexpr float seam = 0.45f;
		sprites.draw(chest_texture, world_to_clip, chest_center + glm::vec2(0.0f, (seam - 1.0f) * 0.5f * chest_height),
			glm::vec2(chest_height, seam * chest_height), 0.0f, false, glm::u8vec4(255), 0.0f, DrawSprites::Submerged,
			glm::vec4(0.0f, 0.0f, 1.0f, seam));
		sprites.draw(chest_texture, world_to_clip, chest_center + glm::vec2(-0.55f, 0.5f * seam * chest_height + 0.85f),
			glm::vec2(chest_height, (1.0f - seam) * chest_height), 0.23f, false, glm::u8vec4(255), 0.0f, DrawSprites::Submerged,
			glm::vec4(0.0f, seam, 1.0f, 1.0f));
	} else {
		sprites.draw(chest_texture, world_to_clip, chest_center, glm::vec2(chest_height),
			0.0f, false, glm::u8vec4(255), 0.0f, DrawSprites::Submerged);
	}
	if (tentacles_distracted) {
		sprites.draw(pearl_texture, world_to_clip, held_pearl, glm::vec2(1.6f),
			0.0f, false, glm::u8vec4(255), 0.0f, DrawSprites::Submerged);
	}
	Body2D const &card = physics.bodies[card_body];
	if (card.active) {
		sprites.draw(keycard_texture, world_to_clip, card.position, glm::vec2(1.85f),
			0.0f, false, glm::u8vec4(255), 0.0f, DrawSprites::Submerged);
	}
	bool unlocked = machine_time >= 0.0f;
	sprites.draw(unlocked ? scanner_unlocked_texture : scanner_locked_texture,
		world_to_clip, scanner_center, glm::vec2(scanner_height),
		0.0f, false, glm::u8vec4(255), 0.0f, DrawSprites::Submerged);
}

float Level2Puzzle::fade_amount() const {
	float hold = tentacles.holding_fish() ? capture_hold_time : death_hold_time;
	return glm::clamp((death_time - hold) / death_fade_time, 0.0f, 1.0f);
}

void Level2Puzzle::hide_pipe(UnderwaterPhysics &physics, glm::vec2 const &position) {
	Body2D &pipe = physics.bodies[pipe_body];
	pipe.radius = door_pipe_size * 0.06f; //rounded end
	pipe.half_segment = door_pipe_size * 0.63f; //straight section on either side
	pipe.position = position;
	pipe.velocity = glm::vec2(0.0f);
	pipe.force = glm::vec2(0.0f);
	pipe.active = false;
	pipe.player_spat = false;
}

void Level2Puzzle::launch_pipe(UnderwaterPhysics &physics) {
	Body2D &pipe = physics.bodies[pipe_body];
	pipe.active = true;
	pipe.apply_impulse(glm::vec2(-pipe_launch_impulse, 0.0f));
}

void Level2Puzzle::lose_pearl() {
	// the arms leave the chest to grab the fish
	if (!tentacles_distracted) return;
	tentacles_distracted = false;
	tentacles_departed = true;
	tentacles.release_pearl();
}

void Level2Puzzle::update_hint(Body2D const &fish, StaticBox2D const &pit, glm::vec2 tunnel_entrance,
	bool tunnel_finished, float elapsed) {
	const float pit_depth = pit.max.y - pit.min.y;
	const float quarter_depth = 0.25f * pit_depth; // one quarter below the pit entrance
	constexpr float hint_depth = 8.0f; // distance below the pit entrance
	constexpr float clam_radius = 14.0f; // leave space outside the open shell
	constexpr float tunnel_radius = 5.0f; // distance from the tunnel opening
	constexpr float chest_hint_range = 4.0f; // distance from the outside of the chest
	constexpr float read_time = 20.0f; // seconds to read on each visit
	Hint wanted = Hint::None;

	// cover the shaft so either side can see the hint
	const float depth = pit.max.y - fish.position.y;
	const bool near_octopus = fish.position.x >= pit.min.x && fish.position.x <= pit.max.x &&
		depth >= hint_depth && depth <= quarter_depth + 5.0f; // stay visible just past the quarter mark

	// remember the danger on the next visit
	if (fish.active) {
		if (hint_deaths.octopus && !tentacles_distracted && !tentacles_departed && near_octopus) {
			wanted = Hint::Octopus;
		} else if (hint_deaths.clam && !clam_wedged && glm::distance(fish.position, clam_center) <= clam_radius) {
			wanted = Hint::Clam;
		}

		// remind the fish about the dark tunnel
		if (!tunnel_finished && hint_deaths.worm && glm::distance(fish.position, tunnel_entrance) <= tunnel_radius) {
			wanted = Hint::Tunnel;
		}

		// look for the key after distracting the octopus
		const glm::vec2 chest_edge = glm::clamp(fish.position, chest.min, chest.max);
		if (!tunnel_finished && tentacles_distracted && !chest_open &&
			glm::distance(fish.position, chest_edge) <= fish.radius + chest_hint_range) {
			wanted = Hint::Chest;
		}
	}

	// show the hint once each visit
	if (wanted != nearby_hint) {
		nearby_hint = wanted;
		hint_seconds_left = wanted == Hint::None ? 0.0f : read_time;
	} else {
		hint_seconds_left = std::max(0.0f, hint_seconds_left - elapsed);
	}
}
