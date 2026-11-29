#include "gameplay/PushSolver.hpp"

#undef NDEBUG
#include <cassert>
#include <iostream>
#include <tuple>

using namespace parabox;

int main() {
    PushSolver chain({{5, 1, -1, {}}}, {{{0, {0, 0}}}, {{0, {1, 0}}}, {{0, {2, 0}}}});
    const auto turn = chain.move(0, {1, 0});
    assert(turn && turn->size() == 3);
    assert((chain.spot(2).cell == Vec{3, 0}));
    chain.apply(*turn, false);
    assert((chain.spot(0).cell == Vec{0, 0} && chain.spot(2).cell == Vec{2, 0}));
    chain.apply(*turn, true);
    assert((chain.spot(0).cell == Vec{1, 0} && chain.spot(2).cell == Vec{3, 0}));

    for (const auto& [start, dir, entry] : std::vector<std::tuple<Vec, Vec, Vec>>{
            {{1, 2}, {1, 0}, {0, 2}}, {{3, 2}, {-1, 0}, {3, 2}},
            {{2, 1}, {0, 1}, {2, 0}}, {{2, 3}, {0, -1}, {2, 3}}}) {
        PushSolver even({{5, 5, -1, {}}, {4, 4, 1, {}}}, {{{0, start}}, {{0, {2, 2}}, 1, false}});
        assert(even.move(0, dir));
        assert((even.spot(0) == Spot{1, entry, false}));
    }

    PushSolver exiting({{5, 4, -1, {}}, {3, 3, 1, {}}},
                       {{{1, {2, 1}}}, {{0, {2, 1}}, 1, false}, {{0, {3, 1}}}});
    const auto exitTurn = exiting.move(0, {1, 0});
    assert(exitTurn && exitTurn->size() == 2);
    assert((exiting.spot(0) == Spot{0, {3, 1}, false} && exiting.spot(2).cell == Vec{4, 1}));
    exiting.apply(*exitTurn, false);
    assert((exiting.spot(0) == Spot{1, {2, 1}, false}));

    PushSolver projection({{6, 4, -1, {}}, {3, 4, 1, {}}, {4, 8, 2, {}}},
                          {{{1, {2, 1}}}, {{0, {2, 1}}, 1, false}, {{0, {3, 1}}, 2, false}});
    assert(projection.move(0, {1, 0}));
    assert((projection.spot(0) == Spot{2, {0, 3}, false}));

    PushSolver mirror({{5, 5, -1, {}}, {4, 4, 1, {}}},
                      {{{0, {1, 2}}}, {{0, {2, 2}, true}, 1, false}});
    assert(mirror.move(0, {1, 0}));
    assert((mirror.spot(0) == Spot{1, {3, 2}, true}));

    PushSolver exitRing({{2, 2, 1, {}}}, {{{0, {1, 0}}}, {{0, {1, 1}}, 0, false}});
    assert(!exitRing.move(0, {1, 0}));
    assert((exitRing.spot(0) == Spot{0, {1, 0}, false}));

    PushSolver entryRing({{3, 3, -1, {}}, {3, 3, 1, {}}},
                         {{{0, {0, 1}}}, {{0, {1, 1}}, 1, false}, {{1, {0, 1}}, 1, false}});
    assert(!entryRing.move(0, {1, 0}));
    assert((entryRing.spot(0) == Spot{0, {0, 1}, false}));

    PushSolver blocked({{4, 1, -1, {{3, 0}}}}, {{{0, {0, 0}}}, {{0, {1, 0}}}, {{0, {2, 0}}}});
    assert(!blocked.move(0, {1, 0}));
    assert((blocked.spot(0).cell == Vec{0, 0} && blocked.spot(2).cell == Vec{2, 0}));
    assert(!blocked.undo());

    std::vector<Entity> longChain;
    for (int column = 0; column < 201; ++column) longChain.push_back({{0, {column, 0}}});
    PushSolver capped({{202, 1, -1, {}}}, std::move(longChain));
    assert(!capped.move(0, {1, 0}));
    assert((capped.spot(200).cell == Vec{200, 0}));

    PushSolver delivery({{4, 1, -1, {}, {{2, 0}}, {{1, 0}}}},
                        {{{0, {0, 0}}}, {{0, {1, 0}}}});
    assert(!delivery.isWin());
    assert(delivery.move(0, {1, 0}));
    assert(delivery.isWin());
    assert(delivery.move(0, {1, 0}));
    assert(!delivery.isWin());
    assert(!delivery.move(0, {1, 0}));
    assert(delivery.undo());
    assert(delivery.isWin());
    assert(delivery.undo());
    assert(!delivery.isWin());
    assert(!delivery.undo());
    assert(delivery.move(0, {1, 0}));
    delivery.reset();
    assert(!delivery.isWin());
    assert((delivery.spot(0).cell == Vec{0, 0} && delivery.spot(1).cell == Vec{1, 0}));
    assert(!delivery.undo());

    PushSolver overlap({{3, 1, -1, {}, {{1, 0}}, {{0, 0}}}},
                       {{{0, {0, 0}}}, {{0, {1, 0}}}});
    assert(overlap.isWin());

    PushSolver wrongOccupants({{3, 1, -1, {}, {{0, 0}}, {{1, 0}}}},
                              {{{0, {0, 0}}}, {{0, {1, 0}}}});
    assert(!wrongOccupants.isWin());

    PushSolver playerOnBoxGoal({{1, 1, -1, {}, {{0, 0}}}}, {{{0, {0, 0}}}});
    assert(!playerOnBoxGoal.isWin());

    PushSolver boxOnPlayerGoal({{3, 1, -1, {}, {}, {{1, 0}}}},
                              {{{0, {0, 0}}}, {{0, {1, 0}}}});
    assert(!boxOnPlayerGoal.isWin());

    auto demo = makeDemoLevel();
    assert(!demo.isWin());
    for (const Vec direction : {Vec{1, 0}, Vec{1, 0}, Vec{0, 1}, Vec{1, 0}, Vec{1, 0}}) {
        assert(demo.move(0, direction));
    }
    assert((demo.spot(0) == Spot{1, {0, 2}, false}));
    assert(!demo.isWin());
    assert(demo.move(0, {-1, 0}));
    assert((demo.spot(0) == Spot{0, {4, 3}, false}));
    assert(demo.undo());
    assert((demo.spot(0) == Spot{1, {0, 2}, false}));
    assert(demo.move(0, {1, 0}));
    assert(demo.move(0, {1, 0}));
    assert(demo.isWin());
    assert(demo.undo());
    assert(!demo.isWin());

    std::cout << "PushSolver scenarios passed\n";
}
