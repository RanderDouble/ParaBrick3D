#pragma once

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

namespace parabox {

struct Vec {
    int x{}, y{};

    bool operator==(Vec other) const { return x == other.x && y == other.y; }
    bool operator<(Vec other) const { return std::tie(x, y) < std::tie(other.x, other.y); }
    Vec operator+(Vec other) const { return {x + other.x, y + other.y}; }
};

struct Spot {
    int room{};
    Vec cell{};
    bool flip{};

    bool operator==(Spot other) const {
        return room == other.room && cell == other.cell && flip == other.flip;
    }
};

struct Room {
    int width{}, height{};
    int exitBox{-1};
    std::set<Vec> walls;
    std::set<Vec> boxGoals{};
    std::set<Vec> playerGoals{};

    bool contains(Vec cell) const {
        return cell.x >= 0 && cell.x < width && cell.y >= 0 && cell.y < height;
    }
};

struct Entity {
    Spot spot;
    int inside{-1};
    bool movable{true};
};

struct Change {
    int entity;
    Spot from, to;

    bool operator==(const Change& other) const {
        return entity == other.entity && from == other.from && to == other.to;
    }
};

struct Turn : std::vector<Change> {
    using vector::vector;
    // 穿箱后的落点无法反推原始方向，重做时也要随回合保留。
    Vec direction{};
};

class PushSolver {
public:
    static constexpr int playerId = 0;

    PushSolver(std::vector<Room> rooms, std::vector<Entity> entities)
        : rooms_(std::move(rooms)), initialEntities_(std::move(entities)),
          entities_(initialEntities_) {}

    const Spot& spot(int entity) const { return entities_.at(entity).spot; }
    const Room& room(int index) const { return rooms_.at(index); }
    const std::vector<Room>& rooms() const { return rooms_; }
    const std::vector<Entity>& entities() const { return entities_; }
    std::size_t stepCount() const { return history_.size(); }
    const std::vector<Vec>& moveDirs() const { return moveDirs_; }

    bool isWin() const {
        const std::map<int, Spot> noEdits;
        bool hasGoal = false;
        for (int index = 0; index < static_cast<int>(rooms_.size()); ++index) {
            hasGoal |= !room(index).boxGoals.empty() || !room(index).playerGoals.empty();
            for (const Vec cell : room(index).boxGoals) {
                if (occupant({index, cell}, noEdits) <= playerId) return false;
            }
            for (const Vec cell : room(index).playerGoals) {
                if (occupant({index, cell}, noEdits) != playerId) return false;
            }
        }
        return hasGoal;
    }

    std::optional<Turn> move(int entity, Vec dir) {
        if ((dir.x == 0) == (dir.y == 0) || dir.x < -1 || dir.x > 1 || dir.y < -1 || dir.y > 1) {
            return std::nullopt;
        }
        const Spot start = spot(entity);
        if (!entities_.at(entity).movable) return std::nullopt;

        const Spot goal{start.room, start.cell + dir, start.flip};
        std::vector<Frame> path;
        std::map<int, Spot> edits;
        budgetExceeded_ = false;
        if (!place({Kind::Slide, entity, start, goal, dir, false}, path, edits)) {
            return std::nullopt;
        }

        Turn turn;
        turn.direction = dir;
        for (const auto& [id, to] : edits) {
            if (!(spot(id) == to)) turn.push_back({id, spot(id), to});
        }
        if (turn.empty()) return std::nullopt;
        apply(turn, true);
        return turn;
    }

    void apply(const Turn& turn, bool forward) {
        if (forward) {
            history_.push_back(turn);
            moveDirs_.push_back(turn.direction);
        }
        for (const auto& change : turn) {
            entities_.at(change.entity).spot = forward ? change.to : change.from;
        }
        if (!forward) {
            if (!history_.empty() && history_.back() == turn) {
                history_.pop_back();
                moveDirs_.pop_back();
            } else {
                history_.clear();
                moveDirs_.clear();
            }
        }
    }

    bool undo() {
        if (history_.empty()) return false;
        apply(history_.back(), false);
        return true;
    }

    void reset() {
        entities_ = initialEntities_;
        history_.clear();
        moveDirs_.clear();
    }

private:
    enum class Kind { Slide, Enter, Exit };
    struct Frame { Kind kind; int entity; Spot from, to; Vec dir; bool portalFlip; };

    std::vector<Room> rooms_;
    std::vector<Entity> initialEntities_;
    std::vector<Entity> entities_;
    std::vector<Turn> history_;
    std::vector<Vec> moveDirs_;
    bool budgetExceeded_{};

    static Vec mirror(Vec dir, bool flip) { return {flip ? -dir.x : dir.x, dir.y}; }

    Spot current(int id, const std::map<int, Spot>& edits) const {
        const auto edit = edits.find(id);
        return edit == edits.end() ? spot(id) : edit->second;
    }

    int occupant(Spot where, const std::map<int, Spot>& edits) const {
        for (int id = 0; id < static_cast<int>(entities_.size()); ++id) {
            const Spot candidate = current(id, edits);
            if (candidate.room == where.room && candidate.cell == where.cell) return id;
        }
        return -1;
    }

    float fraction(const std::vector<Frame>& path, int entity) const {
        float position = 0.5F;
        bool firstExit = true;
        for (const Frame& frame : path) {
            if (frame.entity != entity || frame.kind == Kind::Slide) continue;
            const Spot edge = frame.kind == Kind::Exit ? frame.from : frame.to;
            const Room& edgeRoom = room(edge.room);
            const int index = frame.dir.x ? edge.cell.y : edge.cell.x;
            const float length = static_cast<float>(frame.dir.x ? edgeRoom.height : edgeRoom.width);
            const float lower = static_cast<float>(index) / length;
            const float upper = static_cast<float>(index + 1) / length;
            if (frame.kind == Kind::Exit) {
                position = firstExit ? (static_cast<float>(index) + 0.5F) / length
                                     : lower + (upper - lower) * std::clamp(position, 0.0F, 1.0F);
                firstExit = false;
                if (frame.dir.y && frame.portalFlip) position = 1.0F - position;
            } else {
                if (frame.dir.y && frame.portalFlip) position = 1.0F - position;
                position = upper == lower ? 0.0F
                    : std::clamp((position - lower) / (upper - lower), 0.0F, 1.0F);
            }
        }
        return position;
    }

    bool place(Frame frame, std::vector<Frame>& path, std::map<int, Spot>& edits) {
        if (budgetExceeded_ || path.size() == 200) {
            budgetExceeded_ = true;
            return false;
        }
        if (std::any_of(path.begin(), path.end(), [&](const Frame& old) {
            if (old.entity != frame.entity || old.kind != frame.kind) return false;
            if (frame.kind == Kind::Exit) return old.from.room == frame.from.room && old.dir == frame.dir;
            return old.to.room == frame.to.room && old.to.cell == frame.to.cell &&
                   (frame.kind == Kind::Enter || old.dir == frame.dir);
        })) return false;

        path.push_back(frame);
        const bool success = resolve(frame, path, edits);
        path.pop_back();
        return success;
    }

    bool resolve(Frame frame, std::vector<Frame>& path, std::map<int, Spot>& edits) {
        const Room& destination = room(frame.to.room);
        if (!destination.contains(frame.to.cell)) {
            if (destination.exitBox < 0) return false;
            const Spot portal = current(destination.exitBox, edits);
            const Vec dir = mirror(frame.dir, portal.flip);
            const Spot outside{portal.room, portal.cell + dir, frame.to.flip != portal.flip};
            const Spot edge{frame.to.room,
                            {frame.to.cell.x - frame.dir.x, frame.to.cell.y - frame.dir.y},
                            frame.to.flip};
            return place({Kind::Exit, frame.entity, edge, outside, dir, portal.flip}, path, edits);
        }
        if (destination.walls.find(frame.to.cell) != destination.walls.end()) return false;

        const int other = occupant(frame.to, edits);
        if (other < 0 || other == frame.entity) {
            edits[frame.entity] = frame.to;
            return true;
        }
        const Spot blocker = current(other, edits);
        if (entities_[other].movable) {
            auto trial = edits;
            const Spot pushed{blocker.room, blocker.cell + frame.dir, blocker.flip};
            if (place({Kind::Slide, other, blocker, pushed, frame.dir, false}, path, trial)
                && occupant(frame.to, trial) < 0) {
                trial[frame.entity] = frame.to;
                edits = std::move(trial);
                return true;
            }
            if (budgetExceeded_) return false;
        }
        const int inside = entities_[other].inside;
        if (inside < 0) return false;

        const Room& child = room(inside);
        const Vec dir = mirror(frame.dir, blocker.flip);
        float position = fraction(path, frame.entity);
        if (dir.y && blocker.flip) position = 1.0F - position;
        const int length = dir.x ? child.height : child.width;
        const int index = static_cast<int>(std::floor(position * static_cast<float>(length)));
        const Vec entrance = dir.x ? Vec{dir.x > 0 ? 0 : child.width - 1, index}
                                   : Vec{index, dir.y > 0 ? 0 : child.height - 1};
        if (!child.contains(entrance)) return false;
        const Spot nested{inside, entrance, frame.to.flip != blocker.flip};
        return place({Kind::Enter, frame.entity, frame.from, nested, dir, blocker.flip}, path, edits);
    }
};

inline PushSolver makeDemoLevel() {
    Room yard{8, 6, -1, {{0, 0}, {1, 0}, {2, 0}, {7, 0}, {7, 1}, {7, 2},
                       {7, 3}, {7, 4}, {7, 5}, {0, 1}, {0, 2}, {0, 5}, {1, 5}, {2, 5}},
              {{4, 2}}};
    Room chamber{5, 5, 2, {{0, 0}, {1, 0}, {3, 0}, {4, 0},
                          {0, 4}, {1, 4}, {3, 4}, {4, 4}}, {}, {{2, 2}}};
    return PushSolver({std::move(yard), std::move(chamber)},
                      {{{0, {1, 2}}}, {{0, {3, 2}}}, {{0, {5, 3}}, 1, false}});
}

}
