#pragma once

#include <vector>

namespace parabrick {

enum class Action {
    Up, Down, Left, Right,
    Confirm, Undo, Reset, Fit, OrbitLeft, OrbitRight, ToggleMode, ResetCamera
};

struct Input {
    std::vector<Action> actions;
    bool quit{};
    float orbitX{}, orbitY{};
    float panX{}, panY{};
    float zoom{};
};

}
