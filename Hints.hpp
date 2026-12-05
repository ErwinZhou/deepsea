#pragma once

#include <glm/glm.hpp>
#include <string>

/**
 * Hints System
 * Providing hints as the form of fish kirby talking and floating text
 * Appeared when approaching a puzzle. Hints is not answers. But more guides
 * to help them move forward. 
 * 
 * Two types: "closer-based" ones and "trigger-based" ones. The first one normally involve danger 
 * and it appearsa after the player is killed for the first time by that puzzle and trying to get close again.
 * It appear for 10 seconds within a close range of that puzzle. The other one normally hangs there until the player dies
 * or it solves the puzzle.
 * 
 * Here are some examples:
 * 
 * Level1:
 *  (1) Closer to the big rock: "I am wondering what will happen if hit those cracks..."
 *      - Hint for hitting the big rock's cracks to generate more rocks
 *  (2) Closer to the second wall if they does not hit the big rock and firing both two rocks
 *  at the second wall's crack: "One short. But I did not see any left..."
 *      - Hint for finding another rock but it is not just floating around
 * 
 * Level2:
 *  (1) [Octpus Puzzle] After killed by the octopus and getting closer to it (without triggering it) a second
 *  time: "Maybe I need to find a way to distract it..."
 *      - Hint for moving forward without trying to see if they could avoid being catched by the octopus
 *  (2) [Clam Puzzle] After killed by the clam and getting closer to it without triggering it a second time: 
 *  "What if I could keep the clam open..."
 *     - Hint for using the pipe
 *  (3) [Tunnel Puzzle] After killed by the worm for the first time and getting close to the entrance:
 *  "This tunnel is too dark inside...I should use the lights."
 *     - Hint for using the lights (not providing further hints on the flashlight) but let them not keep trying and 
 *       believe they could outrun the worm by memorizing the tunnel shape
 *  (4) [Chest Puzzle] After solving the octopus puzzle, getting close to the chest but has not solve the tunnel puzzle: 
 *  "I need a key to open it..."
 *     - Hint for finding that key somewhere else
 *  (5) [Mouth Puzzle] After the first rocks start collapsing: "Quickly! I should find somewhere to hide..."
 *     - Hint for going through the big fish's mouth
 * 
 */

/**
 * Puzzle Hints
 */
enum class Hint { None, HangingRock, LastWall, Octopus, Clam, Tunnel, Chest, Mouth };

inline constexpr char const *hint_text[] = {
	"",
	"I am wondering what will happen if hit those cracks...",
	"One short. But I did not see any left...",

	// level two
	"Maybe I need to find a way to distract it...",
	"What if I could keep the clam open...",
	"This tunnel is too dark inside...I should use the lights.",
	"I need a key to open it...",
	"Quickly! I should find somewhere to hide..."
};

void draw_centered_hint(glm::mat4 const &world_to_clip, float view_x, float half_width,
	std::string const &text, glm::vec2 center, float text_height, glm::u8vec4 const &color);
void draw_puzzle_hint(Hint hint, glm::mat4 const &world_to_clip, glm::vec2 fish,
	glm::vec2 view_center, glm::vec2 view_size);
