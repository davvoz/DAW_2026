#include "gui/arrangement/selection_model.hpp"

#include <gtest/gtest.h>

namespace daw::gui::arrangement {
namespace {

TEST(SelectionModelTest, PlainClickReplacesTheSelectionAndClearsTrackSelection) {
    SelectionModel model;
    model.toggleTrack(2);

    model.clickClip(ClipSelection{0, 1}, /*additive=*/false);

    EXPECT_EQ(model.current(), (std::optional<ClipSelection>{ClipSelection{0, 1}}));
    EXPECT_EQ(model.selectedClips(), (std::vector<ClipSelection>{ClipSelection{0, 1}}));
    EXPECT_TRUE(model.selectedTracks().empty());
}

TEST(SelectionModelTest, AdditiveClickTogglesMembership) {
    SelectionModel model;
    model.clickClip(ClipSelection{0, 0}, /*additive=*/false);
    model.clickClip(ClipSelection{0, 1}, /*additive=*/true);
    EXPECT_EQ(model.selectedClips().size(), 2u);
    EXPECT_TRUE(model.isClipSelected(ClipSelection{0, 0}));
    EXPECT_TRUE(model.isClipSelected(ClipSelection{0, 1}));

    model.clickClip(ClipSelection{0, 0}, /*additive=*/true);
    EXPECT_FALSE(model.isClipSelected(ClipSelection{0, 0}));
    EXPECT_TRUE(model.isClipSelected(ClipSelection{0, 1}));
}

TEST(SelectionModelTest, ToggleTrackAddsAndRemovesWithoutTouchingClipSelection) {
    SelectionModel model;
    model.clickClip(ClipSelection{0, 0}, /*additive=*/false);

    model.toggleTrack(3);
    EXPECT_TRUE(model.isTrackSelected(3));
    EXPECT_TRUE(model.isClipSelected(ClipSelection{0, 0}));

    model.toggleTrack(3);
    EXPECT_FALSE(model.isTrackSelected(3));
}

TEST(SelectionModelTest, NotifyClipRemovedDropsCurrentWhenSameTrackAndReindexesLaterClips) {
    SelectionModel model;
    model.addSelectedClip(ClipSelection{1, 0});
    model.addSelectedClip(ClipSelection{1, 2});
    model.addSelectedClip(ClipSelection{1, 3});
    model.setCurrent(ClipSelection{1, 3});

    model.notifyClipRemoved(1, 1);

    // The removed index (1) had no exact-match entry; entries at index > 1 shift down by one.
    EXPECT_EQ(model.selectedClips(), (std::vector<ClipSelection>{ClipSelection{1, 0}, ClipSelection{1, 1},
                                                                   ClipSelection{1, 2}}));
    // Current is dropped because it pointed into the same track the removal happened in --
    // matches the original ArrangementView behavior of resetting selection on any same-track removal.
    EXPECT_FALSE(model.current().has_value());
}

TEST(SelectionModelTest, NotifyClipRemovedErasesTheExactMatch) {
    SelectionModel model;
    model.addSelectedClip(ClipSelection{0, 2});

    model.notifyClipRemoved(0, 2);

    EXPECT_TRUE(model.selectedClips().empty());
}

TEST(SelectionModelTest, NotifyTrackRemovedDropsAndReindexes) {
    SelectionModel model;
    model.addSelectedClip(ClipSelection{1, 0});
    model.addSelectedClip(ClipSelection{2, 0});
    model.addSelectedTrack(1);
    model.addSelectedTrack(2);
    model.setCurrent(ClipSelection{2, 0});

    model.notifyTrackRemoved(1);

    EXPECT_EQ(model.selectedClips(), (std::vector<ClipSelection>{ClipSelection{1, 0}}));
    EXPECT_EQ(model.selectedTracks(), (std::vector<std::size_t>{1}));
    // `current` is only reset when it pointed *exactly* at the removed track, never reindexed
    // when it pointed past it -- this matches the original ArrangementView::drawTimeline
    // track-removal block exactly (selection_ was never decremented there either, only
    // selectedClips_ entries were), so it is preserved here rather than "fixed".
    EXPECT_EQ(model.current(), (std::optional<ClipSelection>{ClipSelection{2, 0}}));
}

TEST(SelectionModelTest, MarqueeSelectsOverlappingCandidatesAndKeepsBaseWhenAdditive) {
    SelectionModel model;
    model.clickClip(ClipSelection{0, 0}, /*additive=*/false);

    model.beginMarquee(10.0f, 10.0f, /*additive=*/true);
    const std::vector<std::pair<ClipSelection, ScreenRect>> candidates{
        {ClipSelection{0, 0}, ScreenRect{0.0f, 0.0f, 5.0f, 5.0f}},   // outside the marquee
        {ClipSelection{1, 0}, ScreenRect{15.0f, 15.0f, 30.0f, 30.0f}},  // overlaps
    };
    model.updateMarquee(20.0f, 20.0f, candidates);

    EXPECT_TRUE(model.isClipSelected(ClipSelection{0, 0}));  // kept: additive base selection
    EXPECT_TRUE(model.isClipSelected(ClipSelection{1, 0}));  // newly overlapped
    EXPECT_EQ(model.selectedClips().size(), 2u);

    model.endMarquee();
    EXPECT_FALSE(model.isMarqueeActive());
}

TEST(SelectionModelTest, NonAdditiveMarqueeClearsPriorSelectionFirst) {
    SelectionModel model;
    model.clickClip(ClipSelection{0, 0}, /*additive=*/false);

    model.beginMarquee(0.0f, 0.0f, /*additive=*/false);
    EXPECT_TRUE(model.selectedClips().empty());
}

TEST(SelectionModelTest, RectsOverlapIsTrueWhenTouchingAtTheEdgeAndFalseJustPastIt) {
    const ScreenRect a{0.0f, 0.0f, 10.0f, 10.0f};
    EXPECT_TRUE(rectsOverlap(a, ScreenRect{10.0f, 10.0f, 20.0f, 20.0f}));
    EXPECT_FALSE(rectsOverlap(a, ScreenRect{10.1f, 10.1f, 20.0f, 20.0f}));
}

}
}
