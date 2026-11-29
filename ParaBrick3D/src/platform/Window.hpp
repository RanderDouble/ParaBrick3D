#pragma once

#include "platform/Input.hpp"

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

    Input pollInput() const;
    void drawableSize(int& width, int& height) const;
    void setTitle(const char* text) const;
    void present() const;

private:
    SDL_Window* window_{};
    void* context_{};
};

}
