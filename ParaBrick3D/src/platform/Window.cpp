#include "platform/Window.hpp"

#include <SDL.h>

#include <optional>
#include <stdexcept>
#include <string>

namespace parabrick {
namespace {

void checkSdl(int result, const char* operation) {
    if (result != 0) throw std::runtime_error(std::string(operation) + ": " + SDL_GetError());
}

std::optional<Action> keyAction(SDL_Keycode key) {
    switch (key) {
        case SDLK_w: case SDLK_UP: return Action::Up;
        case SDLK_s: case SDLK_DOWN: return Action::Down;
        case SDLK_a: case SDLK_LEFT: return Action::Left;
        case SDLK_d: case SDLK_RIGHT: return Action::Right;
        case SDLK_j: case SDLK_RETURN: case SDLK_SPACE: return Action::Confirm;
        case SDLK_k: case SDLK_z: case SDLK_BACKSPACE: return Action::Undo;
        case SDLK_u: case SDLK_r: return Action::Reset;
        case SDLK_i: case SDLK_f: return Action::Fit;
        case SDLK_q: return Action::OrbitLeft;
        case SDLK_e: return Action::OrbitRight;
        case SDLK_TAB: return Action::ToggleMode;
        case SDLK_ESCAPE: return Action::ResetCamera;
        default: return std::nullopt;
    }
}

bool repeatable(Action action) {
    return action == Action::Up || action == Action::Down || action == Action::Left
        || action == Action::Right || action == Action::OrbitLeft || action == Action::OrbitRight;
}

}

Window::Window() {
    SDL_SetMainReady();
    checkSdl(SDL_Init(SDL_INIT_VIDEO), "SDL_Init");
    checkSdl(SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES), "GLES profile");
    checkSdl(SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3), "GLES major version");
    checkSdl(SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0), "GLES minor version");
    checkSdl(SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24), "Depth buffer");
    checkSdl(SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1), "Double buffering");
    window_ = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               width, height, SDL_WINDOW_OPENGL);
    if (!window_) throw std::runtime_error(std::string("SDL_CreateWindow: ") + SDL_GetError());
    context_ = SDL_GL_CreateContext(window_);
    if (!context_) throw std::runtime_error(std::string("SDL_GL_CreateContext: ") + SDL_GetError());
}

Window::~Window() {
    SDL_GL_DeleteContext(context_);
    SDL_DestroyWindow(window_);
    SDL_Quit();
}

Input Window::pollInput() const {
    Input input;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
            case SDL_QUIT:
                input.quit = true;
                break;
            case SDL_KEYDOWN: {
                const auto action = keyAction(event.key.keysym.sym);
                if (action && (!event.key.repeat || repeatable(*action))) {
                    input.actions.push_back(*action);
                }
                break;
            }
            case SDL_MOUSEMOTION:
                if (event.motion.state & SDL_BUTTON_LMASK) {
                    input.orbitX += static_cast<float>(event.motion.xrel);
                    input.orbitY += static_cast<float>(event.motion.yrel);
                }
                if (event.motion.state & (SDL_BUTTON_RMASK | SDL_BUTTON_MMASK)) {
                    input.panX += static_cast<float>(event.motion.xrel);
                    input.panY += static_cast<float>(event.motion.yrel);
                }
                break;
            case SDL_MOUSEWHEEL:
                input.zoom += static_cast<float>(event.wheel.y)
                            * (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0F : 1.0F);
                break;
            default:
                break;
        }
    }
    return input;
}

void Window::drawableSize(int& width, int& height) const {
    SDL_GL_GetDrawableSize(window_, &width, &height);
}

void Window::setTitle(const char* text) const { SDL_SetWindowTitle(window_, text); }

void Window::present() const { SDL_GL_SwapWindow(window_); }

}
