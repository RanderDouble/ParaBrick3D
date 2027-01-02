#include "platform/Window.hpp"

#include <SDL.h>

#include <cmath>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace parabrick {
namespace {

constexpr int axisDeadzone = 8000;

void checkSdl(int result, const char* operation) {
    if (result != 0) throw std::runtime_error(std::string(operation) + ": " + SDL_GetError());
}

std::optional<Action> keyAction(SDL_Keycode key) {
    switch (key) {
        case SDLK_w: return Action::Up;
        case SDLK_s: return Action::Down;
        case SDLK_a: return Action::Left;
        case SDLK_d: return Action::Right;
        case SDLK_SPACE: return Action::Confirm;
        case SDLK_z: return Action::Undo;
        case SDLK_r: return Action::Reset;
        case SDLK_f: return Action::Fit;
        case SDLK_q: return Action::OrbitLeft;
        case SDLK_e: return Action::OrbitRight;
        case SDLK_LEFTBRACKET: return Action::PreviousLevel;
        case SDLK_RIGHTBRACKET: return Action::NextLevel;
        case SDLK_TAB: return Action::ToggleMode;
        case SDLK_ESCAPE: return Action::ResetCamera;
        case SDLK_1: return Action::LevelTool;
        case SDLK_2: return Action::ModelTool;
        case SDLK_3: return Action::TransformTool;
        case SDLK_4: return Action::MaterialTool;
        case SDLK_5: return Action::LightTool;
        case SDLK_6: return Action::FileTool;
        case SDLK_p: return Action::Screenshot;
        case SDLK_h: return Action::Replay;
        case SDLK_t: return Action::NextItem;
        case SDLK_PERIOD: return Action::NextObject;
        case SDLK_n: return Action::Lower;
        case SDLK_m: return Action::Raise;
        case SDLK_v: return Action::Showcase;
        default: return std::nullopt;
    }
}

bool repeatable(Action action) {
    return action == Action::Up || action == Action::Down || action == Action::Left
        || action == Action::Right || action == Action::OrbitLeft || action == Action::OrbitRight
        || action == Action::Lower || action == Action::Raise;
}

std::optional<Action> controllerAction(Uint8 button, bool swapFaceButtons) {
    switch (button) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP: return Action::Up;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return Action::Down;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return Action::Left;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return Action::Right;
        // TrimUI 掌机丝印为任天堂布局（右 A/下 B/上 X/左 Y），而其驱动与 gamecontrollerdb
        // 按 Xbox 方位映射为 b0=a/b1=b/b2=x/b3=y，故在 TrimUI 上将 A<->B、X<->Y 还原为丝印字母。
        case SDL_CONTROLLER_BUTTON_A: return swapFaceButtons ? Action::ButtonB : Action::ButtonA;
        case SDL_CONTROLLER_BUTTON_B: return swapFaceButtons ? Action::ButtonA : Action::ButtonB;
        case SDL_CONTROLLER_BUTTON_X: return swapFaceButtons ? Action::Fit : Action::ButtonX;
        case SDL_CONTROLLER_BUTTON_Y: return swapFaceButtons ? Action::ButtonX : Action::Fit;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return Action::LeftShoulder;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return Action::RightShoulder;
        case SDL_CONTROLLER_BUTTON_LEFTSTICK: return Action::PreviousLevel;
        case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return Action::NextLevel;
        case SDL_CONTROLLER_BUTTON_BACK: return Action::ToggleMode;
        default: return std::nullopt;
    }
}

std::optional<Action> leftStickAction(SDL_GameController* controller, bool& engaged) {
    constexpr int pressThreshold = 16000;
    const int horizontal = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTX);
    const int vertical = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTY);
    const int horizontalMagnitude = std::abs(horizontal);
    const int verticalMagnitude = std::abs(vertical);

    if (engaged) {
        if (horizontalMagnitude <= axisDeadzone && verticalMagnitude <= axisDeadzone) {
            engaged = false;
        }
        return std::nullopt;
    }
    if (horizontalMagnitude < pressThreshold && verticalMagnitude < pressThreshold) {
        return std::nullopt;
    }

    engaged = true;
    if (horizontalMagnitude >= verticalMagnitude) {
        return horizontal < 0 ? Action::Left : Action::Right;
    }
    return vertical < 0 ? Action::Up : Action::Down;
}

float controllerAxis(SDL_GameController* controller, SDL_GameControllerAxis axis) {
    const int value = SDL_GameControllerGetAxis(controller, axis);
    const int magnitude = std::abs(value);
    if (magnitude <= axisDeadzone) return 0.0F;
    const int limit = value < 0 ? -SDL_JOYSTICK_AXIS_MIN : SDL_JOYSTICK_AXIS_MAX;
    const float normalized = static_cast<float>(magnitude - axisDeadzone) / (limit - axisDeadzone);
    return value < 0 ? -normalized : normalized;
}

}

Window::Window() {
    SDL_SetMainReady();
    checkSdl(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER), "SDL_Init");
    constexpr const char* mappingPath = "/usr/trimui/gamecontrollerdb.txt";
    onTrimui_ = std::filesystem::exists(mappingPath);
    usingGamepad_ = onTrimui_;
    const int mappings = SDL_GameControllerAddMappingsFromFile(mappingPath);
    if (mappings < 0 && onTrimui_) {
        checkSdl(mappings, "SDL_GameControllerAddMappingsFromFile");
    }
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

    const int joystickCount = SDL_NumJoysticks();
    for (int deviceIndex = 0; deviceIndex < joystickCount; ++deviceIndex) {
        openController(deviceIndex);
    }
}

Window::~Window() {
    controllers_.clear();
    SDL_GL_DeleteContext(context_);
    SDL_DestroyWindow(window_);
    SDL_Quit();
}

void Window::openController(int deviceIndex) {
    if (!SDL_IsGameController(deviceIndex)) return;
    const SDL_JoystickID instanceId = SDL_JoystickGetDeviceInstanceID(deviceIndex);
    if (instanceId < 0 || controllers_.find(instanceId) != controllers_.end()) return;

    Controller controller;
    controller.handle.reset(SDL_GameControllerOpen(deviceIndex));
    if (!controller.handle) {
        throw std::runtime_error(std::string("SDL_GameControllerOpen: ") + SDL_GetError());
    }
    controllers_.emplace(instanceId, std::move(controller));
}

Input Window::pollInput() {
    Input input;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
            case SDL_QUIT:
                input.quit = true;
                break;
            case SDL_KEYDOWN: {
                usingGamepad_ = false;
                const auto action = keyAction(event.key.keysym.sym);
                if (action && (!event.key.repeat || repeatable(*action))) {
                    input.actions.push_back({*action, event.key.repeat != 0});
                }
                break;
            }
            case SDL_MOUSEBUTTONDOWN:
                usingGamepad_ = false;
                break;
            case SDL_MOUSEMOTION:
                if (event.motion.xrel || event.motion.yrel) usingGamepad_ = false;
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
                usingGamepad_ = false;
                input.zoom += static_cast<float>(event.wheel.y)
                            * (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0F : 1.0F);
                break;
            case SDL_CONTROLLERDEVICEADDED:
                openController(event.cdevice.which);
                break;
            case SDL_CONTROLLERDEVICEREMOVED:
                controllers_.erase(event.cdevice.which);
                if (controllers_.empty()) usingGamepad_ = false;
                break;
            case SDL_CONTROLLERAXISMOTION:
                if (controllers_.count(event.caxis.which) && std::abs(event.caxis.value) > axisDeadzone) {
                    usingGamepad_ = true;
                }
                break;
            case SDL_CONTROLLERBUTTONDOWN: {
                const auto controller = controllers_.find(event.cbutton.which);
                if (controller == controllers_.end()) break;
                usingGamepad_ = true;
                const Uint8 button = event.cbutton.button;
                SDL_GameController* handle = controller->second.handle.get();
                if (button == SDL_CONTROLLER_BUTTON_GUIDE
                    || ((button == SDL_CONTROLLER_BUTTON_BACK || button == SDL_CONTROLLER_BUTTON_START)
                        && SDL_GameControllerGetButton(handle, SDL_CONTROLLER_BUTTON_BACK)
                        && SDL_GameControllerGetButton(handle, SDL_CONTROLLER_BUTTON_START))) {
                    input.quit = true;
                    break;
                }
                // 等 Start 松开再执行单键动作，先按住它再按 Select 退出时保护自建地图。
                if (button == SDL_CONTROLLER_BUTTON_START) break;
                if (const auto action = controllerAction(button, onTrimui_)) {
                    input.actions.push_back({*action});
                }
                break;
            }
            case SDL_CONTROLLERBUTTONUP:
                if (event.cbutton.button == SDL_CONTROLLER_BUTTON_START && controllers_.count(event.cbutton.which)) {
                    input.actions.push_back({Action::Start});
                }
                break;
            default:
                break;
        }
    }

    constexpr float orbitPixelsPerFrame = 6.0F;
    constexpr float zoomStepsPerFrame = 0.15F;
    for (auto& entry : controllers_) {
        Controller& controller = entry.second;
        SDL_GameController* handle = controller.handle.get();
        if (const auto action = leftStickAction(handle, controller.leftStickEngaged)) {
            input.actions.push_back({*action});
        }
        input.orbitX += controllerAxis(handle, SDL_CONTROLLER_AXIS_RIGHTX) * orbitPixelsPerFrame;
        input.orbitY += controllerAxis(handle, SDL_CONTROLLER_AXIS_RIGHTY) * orbitPixelsPerFrame;
        input.zoom += (controllerAxis(handle, SDL_CONTROLLER_AXIS_TRIGGERRIGHT)
                     - controllerAxis(handle, SDL_CONTROLLER_AXIS_TRIGGERLEFT)) * zoomStepsPerFrame;
    }
    return input;
}

void Window::drawableSize(int& width, int& height) const {
    SDL_GL_GetDrawableSize(window_, &width, &height);
}

void Window::setTitle(const char* text) const { SDL_SetWindowTitle(window_, text); }

void Window::present() const { SDL_GL_SwapWindow(window_); }

}
