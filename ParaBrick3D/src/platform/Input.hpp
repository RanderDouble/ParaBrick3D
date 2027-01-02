#pragma once

#include <vector>

namespace parabrick {

enum class Action {
    Up, Down, Left, Right,
    Confirm, Undo, Reset, Fit, OrbitLeft, OrbitRight, ToggleMode, ResetCamera,
    PreviousLevel, NextLevel, LeftShoulder, RightShoulder, ButtonA, ButtonB, ButtonX, Start,
    LevelTool, ModelTool, TransformTool, MaterialTool, LightTool, FileTool, Screenshot, Replay,
    NextItem, NextObject, Lower, Raise, Showcase
};

struct ActionEvent {
    Action action;
    bool repeat{};
};

struct Input {
    std::vector<ActionEvent> actions;
    bool quit{};
    float orbitX{}, orbitY{};
    float panX{}, panY{};
    float zoom{};
};

}
