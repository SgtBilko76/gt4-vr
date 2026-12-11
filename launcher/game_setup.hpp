// First-start setup from the player's own disc image: reads the game program from the ISO and
// bakes in Spec II 1.10's boot patches (specii_patch.hpp) -> core.elf next to ps2run.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace gt4l {

// Reads one file from the root folder of an ISO 9660 image ("SCUS_974.36"; the ";1" is optional).
bool read_iso_file(const std::string &iso, const std::string &name, std::vector<std::uint8_t> &out, std::string &error);

enum class DiscCheck { Missing, Unreadable, NotGt4, WrongVersion, SpecII110 };

// Checks the disc image is Spec II 1.10 (by the SHA-256 of its game program).
DiscCheck check_disc(const std::string &iso, std::string &detail);

// Writes core.elf from the disc. Returns false with a player-readable reason.
bool make_core_elf(const std::string &iso, const std::string &out_path, std::string &error);

}  // namespace gt4l
