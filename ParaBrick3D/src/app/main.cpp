#include "gameplay/PushSolver.hpp"
#include "platform/Window.hpp"
#include "renderer/Renderer.hpp"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <thread>

namespace {

using namespace parabrick;
using parabox::PushSolver;
using parabox::Vec;

int headlessSmoke() {
    auto solver = parabox::makeDemoLevel();
    if (solver.isWin()) {
        std::cerr << "Demo starts in a solved state\n";
        return EXIT_FAILURE;
    }
    for (const Vec dir : {Vec{1, 0}, Vec{1, 0}, Vec{0, 1}, Vec{1, 0},
                          Vec{1, 0}, Vec{1, 0}, Vec{1, 0}}) {
        if (!solver.move(PushSolver::playerId, dir)) {
            std::cerr << "Demo solution contains a blocked move\n";
            return EXIT_FAILURE;
        }
    }
    if (solver.spot(PushSolver::playerId).room != 1 || !solver.isWin()
        || !solver.undo() || solver.isWin()) {
        std::cerr << "Demo did not solve across two rooms and undo the winning move\n";
        return EXIT_FAILURE;
    }
    std::cout << "Headless smoke passed: pushed box, entered nested room, solved, and undid\n";
    return EXIT_SUCCESS;
}

Room sceneRoom(const PushSolver& solver, int roomId) {
    const auto& grid = solver.room(roomId);
    return {
        grid.width, grid.height, roomId == 0 ? "Yard" : "Inner Room",
        {{-0.48F, 0.95F, 0.38F}, {1.0F, 0.91F, 0.82F}, 0.8F},
        {{grid.width * 0.65F, 3.0F, grid.height * 0.55F}, {0.48F, 0.78F, 1.0F}, 1.5F}
    };
}

class Simulator {
public:
    Simulator() {
        fitCamera();
        updateTitle();
    }

    void run() {
        using Clock = std::chrono::steady_clock;
        constexpr auto frameInterval = std::chrono::nanoseconds(1'000'000'000 / 60);
        while (true) {
            const auto frameStart = Clock::now();
            const Input input = window_.pollInput();
            if (input.quit) return;
            for (const Action action : input.actions) handle(action);
            camera_.orbit(-input.orbitX * 0.008F, input.orbitY * 0.008F);
            camera_.pan(input.panX, input.panY, Window::height);
            camera_.zoom(input.zoom);

            int width = 0;
            int height = 0;
            window_.drawableSize(width, height);
            if (width > 0 && height > 0) {
                renderer_.render(solver_, roomId_, room_, camera_, width, height);
                window_.present();
            }
            std::this_thread::sleep_until(frameStart + frameInterval);
        }
    }

private:
    Window window_;
    Renderer renderer_;
    PushSolver solver_{parabox::makeDemoLevel()};
    OrbitCamera camera_;
    int roomId_{solver_.spot(PushSolver::playerId).room};
    Room room_{sceneRoom(solver_, roomId_)};
    bool workshop_{};
    bool won_{solver_.isWin()};

    void fitCamera() {
        constexpr float aspect = static_cast<float>(Window::width) / Window::height;
        camera_.fit({-0.5F, -0.27F, -0.5F}, {room_.width - 0.5F, 0.96F, room_.height - 0.5F}, aspect);
    }

    void updateTitle() const {
        const std::string title = std::string(Window::title) + " | "
            + (workshop_ ? "Workshop" : "Play") + " | " + room_.name
            + (won_ ? (workshop_ ? " | Solved" : " | Solved  [A: Replay]") : "");
        window_.setTitle(title.c_str());
    }

    void move(Vec dir) {
        if (workshop_) {
            camera_.pan(-dir.x * 32.0F, -dir.y * 32.0F, Window::height);
        } else {
            solver_.move(PushSolver::playerId, dir);
        }
    }

    void handle(Action action) {
        switch (action) {
            case Action::Up: move({0, -1}); break;
            case Action::Down: move({0, 1}); break;
            case Action::Left: move({-1, 0}); break;
            case Action::Right: move({1, 0}); break;
            case Action::Confirm:
                if (won_ && !workshop_) solver_.reset();
                break;
            case Action::Undo: solver_.undo(); break;
            case Action::Reset: solver_.reset(); break;
            case Action::Fit: fitCamera(); break;
            case Action::OrbitLeft: camera_.orbit(-0.17F, 0); break;
            case Action::OrbitRight: camera_.orbit(0.17F, 0); break;
            case Action::ToggleMode: workshop_ = !workshop_; break;
            case Action::ResetCamera:
                camera_ = OrbitCamera{};
                fitCamera();
                break;
        }

        const int currentRoom = solver_.spot(PushSolver::playerId).room;
        const bool won = solver_.isWin();
        const bool roomChanged = currentRoom != roomId_;
        if (roomChanged) {
            roomId_ = currentRoom;
            room_ = sceneRoom(solver_, roomId_);
            fitCamera();
        }
        if (roomChanged || won != won_ || action == Action::ToggleMode) {
            won_ = won;
            updateTitle();
        }
    }
};

}

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--headless-smoke") {
        return headlessSmoke();
    }
    if (argc != 1) {
        std::cerr << "Usage: parabrick3d [--headless-smoke]\n";
        return EXIT_FAILURE;
    }
    Simulator simulator;
    simulator.run();
}
