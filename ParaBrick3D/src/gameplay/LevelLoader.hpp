#pragma once

#include "gameplay/PushSolver.hpp"
#include "scene/SceneTypes.hpp"

#include <nlohmann/json.hpp>

#include <array>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace parabrick {

inline constexpr std::array<std::string_view, 21> levelIds{
    "l01-enter-two-sides", "l02-separate", "l03-round-corners", "l04-elbow-finish-idiom", "l05-enter",
    "l06-exit-all-sides", "l07-carry", "l08-turn-around", "l09-load-elbow", "l10-pack",
    "l11-narrow-door-two-deep", "l12-ref", "l13-cannon", "l14-ref-turn-around", "l15-nest-ref",
    "l16-ref-carry-simple", "l17-flip-first", "l18-flip-ref-maze", "l19-flip-elbows", "l20-flip-ref-basket",
    "l21-gallery"
};

enum class Brush { Wall, Floor, Crate, Player, BoxGoal, PlayerGoal, Portal, Size };

struct Level {
    std::string id;
    std::string title;
    std::vector<Room> rooms;
    parabox::PushSolver solver;
    nlohmann::json decoration;

    bool paint(parabox::Vec cell, Brush brush);
    bool resizeRoom(int deltaWidth, int deltaHeight);
    void syncRoomSizes();
};

Level makeBlankLevel();
std::filesystem::path assetsDirectory(const std::filesystem::path& executable);
Level loadLevel(const std::filesystem::path& file);
void saveLevelJson(const Level& level, const std::filesystem::path& file);
Level loadSavedLevel(const std::filesystem::path& file);

}
