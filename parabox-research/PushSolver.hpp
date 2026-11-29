#pragma once

#include <algorithm>
#include <cmath>
#include <compare>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace parabox {
struct Vec {
    int x{}, y{};
    auto operator<=>(const Vec&) const = default;
    Vec operator+(Vec other) const { return {x + other.x, y + other.y}; }
};
struct Spot {
    int room{};
    Vec cell{};
    bool flip{};
    auto operator<=>(const Spot&) const = default;
};
struct Room {
    int width{}, height{};
    int exitBox{-1};
    std::set<Vec> walls;
    bool contains(Vec p) const { return p.x >= 0 && p.x < width && p.y >= 0 && p.y < height; }
};
struct Entity { Spot spot; int inside{-1}; bool movable{true}; };
struct Change { int entity; Spot from, to; };
using Turn = std::vector<Change>;

class PushSolver {
public:
    PushSolver(std::vector<Room> rooms, std::vector<Entity> entities)
        : rooms_(std::move(rooms)), entities_(std::move(entities)) {}
    const Spot& spot(int entity) const { return entities_.at(entity).spot; }

    std::optional<Turn> move(int entity, Vec dir) {
        if ((dir.x == 0) == (dir.y == 0) || dir.x < -1 || dir.x > 1 || dir.y < -1 || dir.y > 1)
            return std::nullopt;
        const Spot start = spot(entity);
        if (!entities_.at(entity).movable) return std::nullopt;
        const Spot goal{start.room, start.cell + dir, start.flip};
        std::vector<Frame> path;
        std::map<int, Spot> edits;
        budgetExceeded_ = false;
        if (!place({Kind::Slide, entity, start, goal, dir, false}, path, edits)) return std::nullopt;
        Turn turn;
        for (const auto& [id, to] : edits)
            if (spot(id) != to) turn.push_back({id, spot(id), to});
        if (turn.empty()) return std::nullopt;
        apply(turn, true);
        return turn;
    }

    void apply(const Turn& turn, bool forward) {
        for (const auto& change : turn)
            entities_.at(change.entity).spot = forward ? change.to : change.from;
    }

private:
    enum class Kind { Slide, Enter, Exit };
    struct Frame { Kind kind; int entity; Spot from, to; Vec dir; bool portalFlip; };
    std::vector<Room> rooms_;
    std::vector<Entity> entities_;
    bool budgetExceeded_{};

    static Vec mirror(Vec d, bool flip) { return {flip ? -d.x : d.x, d.y}; }
    Spot current(int id, const std::map<int, Spot>& edits) const {
        const auto it = edits.find(id);
        return it == edits.end() ? spot(id) : it->second;
    }
    int occupant(Spot where, const std::map<int, Spot>& edits) const {
        for (int id = 0; id < static_cast<int>(entities_.size()); ++id) {
            const Spot candidate = current(id, edits);
            if (candidate.room == where.room && candidate.cell == where.cell) return id;
        }
        return -1;
    }
    float fraction(const std::vector<Frame>& path, int entity) const {
        float t = 0.5F;
        bool firstExit = true;
        for (const Frame& f : path) {
            if (f.entity != entity || f.kind == Kind::Slide) continue;
            const Spot edge = f.kind == Kind::Exit ? f.from : f.to;
            const Room& room = rooms_.at(edge.room);
            const int index = f.dir.x ? edge.cell.y : edge.cell.x;
            const int length = f.dir.x ? room.height : room.width;
            const float lo = static_cast<float>(index) / static_cast<float>(length);
            const float hi = static_cast<float>(index + 1) / static_cast<float>(length);
            if (f.kind == Kind::Exit) {
                t = firstExit ? (static_cast<float>(index) + 0.5F) / static_cast<float>(length)
                              : lo + (hi - lo) * std::clamp(t, 0.0F, 1.0F);
                firstExit = false;
                if (f.dir.y && f.portalFlip) t = 1.0F - t;
            } else {
                if (f.dir.y && f.portalFlip) t = 1.0F - t;
                t = hi == lo ? 0.0F : std::clamp((t - lo) / (hi - lo), 0.0F, 1.0F);
            }
        }
        return t;
    }
    bool place(Frame f, std::vector<Frame>& path, std::map<int, Spot>& edits) {
        if (budgetExceeded_ || path.size() == 200) {
            budgetExceeded_ = true;
            return false;
        }
        if (std::ranges::any_of(path, [&](const Frame& old) {
            if (old.entity != f.entity || old.kind != f.kind) return false;
            if (f.kind == Kind::Exit) return old.from.room == f.from.room && old.dir == f.dir;
            return old.to.room == f.to.room && old.to.cell == f.to.cell &&
                   (f.kind == Kind::Enter || old.dir == f.dir);
        })) return false;
        path.push_back(f);
        const bool success = resolve(f, path, edits);
        path.pop_back();
        return success;
    }
    bool resolve(Frame f, std::vector<Frame>& path, std::map<int, Spot>& edits) {
        const Room& room = rooms_.at(f.to.room);
        if (!room.contains(f.to.cell)) {
            if (room.exitBox < 0) return false;
            const Spot portal = current(room.exitBox, edits);
            const Vec dir = mirror(f.dir, portal.flip);
            const Spot outside{portal.room, portal.cell + dir, f.to.flip != portal.flip};
            const Spot edge{f.to.room, {f.to.cell.x - f.dir.x, f.to.cell.y - f.dir.y}, f.to.flip};
            return place({Kind::Exit, f.entity, edge, outside, dir, portal.flip}, path, edits);
        }
        if (room.walls.contains(f.to.cell)) return false;
        const int other = occupant(f.to, edits);
        if (other < 0 || other == f.entity) {
            edits[f.entity] = f.to;
            return true;
        }
        const Spot blocker = current(other, edits);
        if (entities_[other].movable) {
            auto trial = edits;
            if (place({Kind::Slide, other, blocker, {blocker.room, blocker.cell + f.dir, blocker.flip},
                       f.dir, false}, path, trial)) {
                if (occupant(f.to, trial) < 0) {
                    trial[f.entity] = f.to;
                    edits = std::move(trial);
                    return true;
                }
            }
            if (budgetExceeded_) return false;
        }
        const int inside = entities_[other].inside;
        if (inside < 0) return false;
        const Room& child = rooms_.at(inside);
        const Vec dir = mirror(f.dir, blocker.flip);
        float t = fraction(path, f.entity);
        if (dir.y && blocker.flip) t = 1.0F - t;
        const int edgeLength = dir.x ? child.height : child.width;
        const int index = static_cast<int>(std::floor(t * static_cast<float>(edgeLength)));
        const Vec entrance = dir.x ? Vec{dir.x > 0 ? 0 : child.width - 1, index}
                                   : Vec{index, dir.y > 0 ? 0 : child.height - 1};
        if (!child.contains(entrance)) return false;
        const Spot destination{inside, entrance, f.to.flip != blocker.flip};
        return place({Kind::Enter, f.entity, f.from, destination, dir, blocker.flip}, path, edits);
    }
};
}  // namespace parabox
