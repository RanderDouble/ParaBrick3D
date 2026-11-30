#pragma once

#include "platform/Input.hpp"

#include <SDL_gamecontroller.h>

#include <memory>
#include <unordered_map>

struct SDL_Window;

namespace parabrick {

class Window {
public:
    static constexpr int width = 1024;
    static constexpr int height = 768;
    static constexpr const char* title = "ParaBrick 3D - TrimUI Brick Pro Simulator";

    Window();
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    Input pollInput();
    void drawableSize(int& width, int& height) const;
    void setTitle(const char* text) const;
    void present() const;

private:
    struct Controller {
        std::unique_ptr<SDL_GameController, decltype(&SDL_GameControllerClose)>
            handle{nullptr, SDL_GameControllerClose};
        bool leftStickEngaged{};
    };

    void openController(int deviceIndex);

    SDL_Window* window_{};
    void* context_{};
    std::unordered_map<SDL_JoystickID, Controller> controllers_;
};

}
