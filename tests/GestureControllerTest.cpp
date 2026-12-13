#include <hypr-radiant/input/SwipeTracker.hpp>

#include <cassert>
#include <iostream>
#include <utility>

using namespace hypr_radiant;

namespace {

void upwardSwipeOpensAndCommitsByDistance() {
    SwipeTracker tracker;
    tracker.begin(4, false, false, 4, 300.0);
    const auto update = tracker.update(2.0, -150.0, 100);
    assert(update.recognized);
    assert(update.justRecognized);
    assert(update.action == SwipeAction::OpenOverview);
    assert(update.progress == 0.5);
    const auto end = tracker.end(false);
    assert(end.recognized);
    assert(end.commit);
}

void downwardSwipeClosesAnActiveOverview() {
    SwipeTracker tracker;
    tracker.begin(3, true, false, 3, 300.0);
    const auto update = tracker.update(0.0, 90.0, 100);
    assert(update.recognized);
    assert(update.action == SwipeAction::CloseOverview);
    const auto end = tracker.end(false);
    assert(end.recognized);
    assert(!end.commit);
}

void horizontalAndWrongFingerGesturesPassThrough() {
    SwipeTracker tracker;
    tracker.begin(3, false, false, 4, 300.0);
    assert(!tracker.update(0.0, -200.0, 100).recognized);
    assert(!tracker.end(false).recognized);

    for (double x : {-80.0, 0.0, 80.0}) {
        tracker.begin(4, false, false, 4, 300.0);
        assert(!tracker.update(x, x == 0.0 ? 80.0 : -20.0, 100).recognized);
        assert(!tracker.end(false).recognized);
    }
}

void overviewBlocksBackgroundSwipes() {
    SwipeTracker tracker;
    for (const auto& [x, y] : {std::pair{-80, 0}, {80, 0}, {0, -80}, {0, 80}}) {
        for (bool open : {false, true}) {
            tracker.begin(3, open, false, 4, 300.0);
            assert(tracker.capturesSwipe() == open);
            assert(!tracker.update(x, y, 100).recognized);
            assert(tracker.capturesSwipe() == open);
            assert(!tracker.end(false).recognized);
            assert(!tracker.capturesSwipe());
        }
    }

    // Capture before direction recognition, even for a cancelled swipe.
    tracker.begin(4, true, false, 4, 300.0);
    assert(tracker.capturesSwipe());
    assert(!tracker.update(1, 1, 100).recognized);
    assert(tracker.capturesSwipe());
    assert(!tracker.end(true).recognized);
    assert(!tracker.capturesSwipe());

    tracker.begin(4, true, false, 4, 300.0, false);
    assert(!tracker.update(0, 200, 100).recognized);
    assert(tracker.capturesSwipe());
    assert(!tracker.end(false).recognized);
}

void cancelledGestureNeverCommits() {
    SwipeTracker tracker;
    tracker.begin(3, false, false, 3, 300.0);
    assert(tracker.update(0.0, -240.0, 100).recognized);
    const auto end = tracker.end(true);
    assert(end.recognized);
    assert(!end.commit);
}

void activeOverviewGesturesControlShelfAndWorkspaces() {
    SwipeTracker tracker;
    tracker.begin(3, true, false, 3, 300.0);
    assert(tracker.update(0.0, -90.0, 100).action == SwipeAction::RevealShelf);
    assert(tracker.end(false).commit);

    tracker.begin(3, true, true, 3, 300.0);
    assert(tracker.update(0.0, 90.0, 200).action == SwipeAction::HideShelf);

    tracker.begin(3, true, false, 3, 300.0);
    assert(tracker.update(-90.0, 0.0, 300).action == SwipeAction::NextWorkspace);
    assert(tracker.end(false).commit);
}

} // namespace

int main() {
    upwardSwipeOpensAndCommitsByDistance();
    downwardSwipeClosesAnActiveOverview();
    horizontalAndWrongFingerGesturesPassThrough();
    overviewBlocksBackgroundSwipes();
    cancelledGestureNeverCommits();
    activeOverviewGesturesControlShelfAndWorkspaces();
    std::cout << "GestureControllerTest passed\n";
    return 0;
}
