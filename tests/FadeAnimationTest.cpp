#include <hypr-radiant/render/FadeAnimation.hpp>

#include <array>
#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>
#include <vector>

using namespace hypr_radiant;

namespace {

void hideImmediateResetsToInvisible() {
    auto animation = FadeAnimation{};
    animation.animateTo(true, 50);
    animation.hideImmediate();

    assert(animation.value() == 0.0);
    assert(!animation.running());
    assert(!animation.renderable());
}

void zeroDurationVisibilityJumpRendersImmediately() {
    auto animation = FadeAnimation{};
    animation.animateTo(true, 0);

    assert(animation.value() == 1.0);
    assert(!animation.running());
    assert(animation.renderable());
}

void positiveDurationVisibilityStartsRunning() {
    auto animation = FadeAnimation{};
    animation.animateTo(true, 50);

    assert(animation.running());
    assert(animation.renderable());
    assert(animation.targetVisible());
}

void quattroCurveArrivesFastAndLeavesSoftly() {
    assert(easedAnimationProgress(AnimationCurve::Quattro, 0.0, true) == 0.0);
    assert(easedAnimationProgress(AnimationCurve::Quattro, 1.0, true) == 1.0);
    assert(easedAnimationProgress(AnimationCurve::Quattro, 0.5, true) > 0.80);
    assert(easedAnimationProgress(AnimationCurve::Quattro, 0.5, false) < 0.20);
    assert(easedAnimationProgress(AnimationCurve::Smooth, 0.5, true) == 0.5);
}

void themedCurvesHaveDistinctCadenceAndStableEndpoints() {
    constexpr std::array curves{
        AnimationCurve::Cyberpunk,
        AnimationCurve::Tron,
        AnimationCurve::Elegant,
    };
    for (const auto curve : curves) {
        assert(easedAnimationProgress(curve, 0.0, true) == 0.0);
        assert(easedAnimationProgress(curve, 1.0, true) == 1.0);
        assert(easedAnimationProgress(curve, 0.4, true) > 0.0);
        assert(easedAnimationProgress(curve, 0.4, true) < 1.0);
    }

    const auto cyberpunk = easedAnimationProgress(AnimationCurve::Cyberpunk, 0.4, true);
    const auto tron = easedAnimationProgress(AnimationCurve::Tron, 0.4, true);
    const auto elegant = easedAnimationProgress(AnimationCurve::Elegant, 0.4, true);
    assert(cyberpunk != tron);
    assert(tron != elegant);
    assert(cyberpunk != elegant);
}

void visibleFadeIsMonotonic() {
    auto animation = FadeAnimation{};
    animation.hideImmediate();
    animation.animateTo(true, 60);

    std::vector<double> samples;
    samples.push_back(animation.value());

    for (int index = 0; index < 8; ++index) {
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
        samples.push_back(animation.value());
    }

    for (std::size_t index = 1; index < samples.size(); ++index)
        assert(samples[index] + 0.0001 >= samples[index - 1]);

    assert(samples.back() <= 1.0);
    assert(animation.value() == 1.0);
    assert(!animation.running());
}

void hiddenFadeIsMonotonicAndReachesZero() {
    auto animation = FadeAnimation{};
    animation.animateTo(true, 0);
    animation.animateTo(false, 60);

    assert(animation.running());
    assert(animation.renderable());

    std::vector<double> samples;
    samples.push_back(animation.value());

    for (int index = 0; index < 8; ++index) {
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
        samples.push_back(animation.value());
    }

    for (std::size_t index = 1; index < samples.size(); ++index)
        assert(samples[index] <= samples[index - 1] + 0.0001);

    assert(samples.back() >= 0.0);
    assert(animation.value() == 0.0);
    assert(!animation.running());
    assert(!animation.renderable());
}

void easeOutMatchesTheShellCurve() {
    // cubic-bezier(0.23, 1, 0.32, 1): most of the distance is covered early, in either direction.
    for (const auto opening : {true, false}) {
        assert(easedAnimationProgress(AnimationCurve::EaseOut, 0.0, opening) == 0.0);
        assert(easedAnimationProgress(AnimationCurve::EaseOut, 1.0, opening) == 1.0);
        assert(easedAnimationProgress(AnimationCurve::EaseOut, 0.25, opening) > 0.6);
        assert(easedAnimationProgress(AnimationCurve::EaseOut, 0.5, opening) > 0.9);
        auto previous = 0.0;
        for (int step = 1; step <= 100; ++step) {
            const auto value = easedAnimationProgress(AnimationCurve::EaseOut, step / 100.0, opening);
            assert(value >= previous && value <= 1.0);
            previous = value;
        }
    }
}

} // namespace

int main() {
    easeOutMatchesTheShellCurve();
    hideImmediateResetsToInvisible();
    zeroDurationVisibilityJumpRendersImmediately();
    positiveDurationVisibilityStartsRunning();
    quattroCurveArrivesFastAndLeavesSoftly();
    themedCurvesHaveDistinctCadenceAndStableEndpoints();
    visibleFadeIsMonotonic();
    hiddenFadeIsMonotonicAndReachesZero();
    std::cout << "FadeAnimationTest passed\n";
    return 0;
}
