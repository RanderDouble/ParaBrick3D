#include "renderer/Renderer.hpp"

#undef NDEBUG
#include <cassert>
#include <map>

namespace {

using namespace parabrick;
using parabox::Vec;
constexpr int player = parabox::PushSolver::playerId;
constexpr Vec right{1, 0}, left{-1, 0}, up{0, -1}, down{0, 1};

bool close(float a, float b) {
    return std::abs(a - b) < 0.00001F;
}

bool same(Vec3 a, Vec3 b) {
    return close(a.x, b.x) && close(a.y, b.y) && close(a.z, b.z);
}

void checkColors(const Level& first, const Level& narrowDoor) {
    assert(same(playerColor, {0.7F, 0, 0.42F}));
    assert(same(crateColor, {1, 0.68F, 0.2F}));
    assert(same(hsvToRgb(1, 1, 1), {1, 0, 0}));
    const auto shell = linearRgb(playerColor);
    assert(shell.x > shell.z && shell.z > shell.y);
    assert(close(shell.x, std::pow(0.7F, 2.2F)));
    const auto gray = roomColors(first.rooms[0].hsv, 0.995F);
    for (const auto rgb : {gray.floor, gray.wall}) {
        assert(close(rgb.x, rgb.y) && close(rgb.y, rgb.z));
    }
    // r + 0.005 = 1 时对数项为零，地面和墙分别取 V 的 0.45 和 1 倍。
    assert(close(gray.floor.x, std::pow(0.36F, 2.2F)));
    assert(close(gray.wall.x, std::pow(0.8F, 2.2F)));
    const auto blue = roomColors(narrowDoor.rooms[0].hsv, 0.65F);
    const auto green = roomColors(narrowDoor.rooms[1].hsv, 0.65F);
    for (const auto rgb : {blue.floor, blue.wall}) assert(rgb.z > rgb.y && rgb.y > rgb.x);
    for (const auto rgb : {green.floor, green.wall}) assert(rgb.y > rgb.z && rgb.z > rgb.x);
    const auto preview = roomColors(narrowDoor.rooms[0].hsv, 0.08F, 1);
    for (const auto colors : {gray, blue, green, preview}) {
        const auto value = [](Vec3 color) { return std::pow(std::max({color.x, color.y, color.z}), 1 / 2.2F); };
        assert(value(colors.wall) + 0.00001F >= 1.8F * value(colors.floor));
    }
    assert(roomColors(narrowDoor.rooms[0].hsv, 0.08F).floor.z > blue.floor.z);
    assert(close(roomColors(first.rooms[0].hsv, 0.995F, 1).floor.x, std::pow(0.54F, 2.2F)));
}

void checkIdle(const Level& level) {
    Particles particles;
    Animation animation;
    for (int frame = 0; frame < 600; ++frame) {
        particles.advance(1.0F / 60);
        particles.emitIdle(level, animation);
        int players = 0, portals = 0;
        for (const auto& p : particles) {
            assert(p.room == 0 && p.velocity.y > 0);
            assert(p.size >= 0.05F && p.size <= 0.09F);
            assert(p.lifetime >= 0.7F && p.lifetime <= 1.3F);
            assert(p.remaining > 0 && p.remaining <= p.lifetime);
            const bool shell = same(p.color, playerColor);
            if (shell) ++players;
            else {
                assert(same(p.color, {0.2F, 0.52F, 1}));
                ++portals;
            }
            const Vec3 offset = p.position - position(level.solver.spot(shell ? player : 2).cell);
            if (!shell && p.lifetime == p.remaining) assert(offset.y >= 0.74F && offset.y <= 1.01F);
            const float edge = std::max(std::abs(offset.x), std::abs(offset.z));
            assert(edge >= 0.48F && edge <= 0.8F);
            assert(offset.x * p.velocity.x + offset.z * p.velocity.z > 0);
        }
        assert(players >= 2 && players <= 4 && portals >= 2 && portals <= 4);
    }
    particles.clear();
    assert(particles.size() == 0);
    particles.emitIdle(level, animation);
    const auto first = *particles.begin();
    particles.advance(0.1F);
    assert(same(particles.begin()->position, first.position + first.velocity * 0.1F));
    assert(close(particles.begin()->remaining, first.remaining - 0.1F));
    particles.advance(1.3F);
    assert(particles.size() == 0);
}

bool step(Level& level, Particles& particles, Vec direction) {
    const auto from = level.solver.spot(player);
    const auto dir = roomDirection(direction, from.flip);
    const auto turn = level.solver.move(player, dir);
    particles.onMove(level, from, dir, turn);
    return turn.has_value();
}

int matching(const Particles& particles, int room, Vec3 color) {
    return std::count_if(particles.begin(), particles.end(), [&](const Particle& p) {
        return p.room == room && same(p.color, color);
    });
}

void checkContact(Level level, Level corners) {
    Particles particles;
    assert(step(level, particles, left));
    assert(matching(particles, 0, playerColor) == 5);
    assert(!step(level, particles, left));
    assert(matching(particles, 0, {0.8F, 0.8F, 0.8F}) == 6);
    for (int i = 0; i < 60; ++i) assert(!step(level, particles, left));
    assert(particles.size() == 256);
    particles.advance(1);
    assert(particles.size() == 0);
    for (auto dir : {right, right, down, down, right}) assert(step(level, particles, dir));
    assert(matching(particles, 0, crateColor) == 6);
    assert(!step(level, particles, right));
    assert(matching(particles, 0, crateColor) == 12);
    for (const auto& p : particles) {
        if (same(p.color, crateColor)) assert(close(p.position.y, 0.68F));
    }
    particles.clear();
    for (auto dir : {left, left, up}) assert(step(corners, particles, dir));
    assert(matching(particles, 0, {0.2F, 0.52F, 1}) == 6);
}

void checkPassage(Level level, Level mirror) {
    Particles particles;
    const Vec3 blue{0.2F, 0.52F, 1};
    for (auto dir : {right, right, up, right}) assert(step(level, particles, dir));
    assert(particles.size() == 11 && matching(particles, 1, blue) == 11);
    for (const auto& p : particles) assert(close(p.position.x, -0.5F));
    assert(step(level, particles, left));
    assert(particles.size() == 11 && matching(particles, 0, blue) == 11);
    for (const auto& p : particles) assert(close(p.position.x, 4.5F));
    particles.clear();
    for (auto dir : {right, down, down, right, right}) assert(step(mirror, particles, dir));
    assert(particles.size() == 11 && matching(particles, 0, blue) == 11);
    for (const auto& p : particles) assert(close(p.position.x, 2.5F));
    assert(step(mirror, particles, left));
    assert(particles.size() == 11 && matching(particles, 0, blue) == 11);
    for (const auto& p : particles) assert(close(p.position.x, 8.5F));
}

void checkVictory(Level level) {
    Particles particles;
    const std::map<char, Vec> directions{{'W', up}, {'S', down}, {'A', left}, {'D', right}};
    for (char key : std::string_view("DDDWWAAASAAWWDDSAASS")) {
        particles.advance(2);
        assert(step(level, particles, directions.at(key)));
    }
    assert(level.solver.isWin());
    const auto& grid = level.solver.room(0);
    const Vec3 bright{1, 1, 1};
    assert(matching(particles, 0, bright) == 20);
    for (const auto* cells : {&grid.playerGoals, &grid.boxGoals}) {
        for (const auto cell : *cells) {
            assert(std::any_of(particles.begin(), particles.end(), [&](const Particle& p) {
                const auto offset = p.position - position(cell);
                return same(p.color, bright) && offset.y > 1
                    && std::abs(offset.x) < 0.5F && std::abs(offset.z) < 0.5F;
            }));
        }
    }
    particles.advance(0.2F);
    assert(close(particles.victory(), 0.5F));
    assert(!step(level, particles, down));
    assert(matching(particles, 0, bright) == 20);
    particles.advance(1.2F);
    assert(particles.victory() == 1 && particles.size() == 0);
    particles.clear();
    assert(particles.victory() == 0);
}

}

int main(int, char** argv) {
    const auto levels = assetsDirectory(argv[0]) / "levels";
    const auto first = loadLevel(levels / "l01-enter-two-sides.json");
    checkColors(first, loadLevel(levels / "l11-narrow-door-two-deep.json"));
    checkIdle(first);
    checkContact(first, loadLevel(levels / "l03-round-corners.json"));
    checkPassage(first, loadLevel(levels / "l17-flip-first.json"));
    checkVictory(loadLevel(levels / "l02-separate.json"));
}
