#pragma once
#include "Grid.h"
// D39 — Auto, Fixed and Free grids with triplet and dotted feels, anchored to the meter map's bars.
namespace grid = composer::grid;

static bool near(double a, double b) { return std::abs(a - b) < 1.0e-9; }

static void checkGridArithmetic()
{
    using grid::Feel;
    require(near(grid::step(16, Feel::straight, 4), 0.25) && near(grid::step(8, Feel::triplet, 4), 1.0 / 3.0)
                && near(grid::step(8, Feel::dotted, 4), 0.75) && near(grid::step(grid::bar, Feel::triplet, 3.5), 3.5),
            "Straight, triplet, dotted and Bar steps are in quarter-note beats");
    require(near(grid::step(1, Feel::straight, 3), 3), "No step is longer than its bar");

    const grid::Setting automatic { grid::Mode::automatic, 16, Feel::straight };
    require(grid::resolve(automatic, 88, 4) == 16 && grid::resolve(automatic, 320, 4) == 64
                && grid::resolve(automatic, 18, 4) == 4 && grid::resolve(automatic, 2, 4) == grid::bar,
            "Auto picks the finest value at least 16 px wide, else Bar");
    require(grid::resolve({ grid::Mode::fixed, 8, Feel::straight }, 320, 4) == 8, "A fixed value ignores the zoom");

    // 7/8 bars are 3.5 beats: quarter-note targets restart at every bar instead of drifting.
    const std::vector<composer::meter::Change> sevenEight { {0, 7, 8} };
    require(near(grid::snap(sevenEight, 4, Feel::straight, 4.4, grid::Rounding::nearest), 4.5),
            "A 1/4 grid in 7/8 restarts at the second bar");
    require(near(grid::snap(sevenEight, 4, Feel::straight, 6.9, grid::Rounding::nearest), 7.0),
            "The next bar start is the nearest target at the end of a bar");
    require(near(grid::snap(sevenEight, 4, Feel::straight, 6.9, grid::Rounding::down), 6.5), "Rounding down stays in the cell");
    const auto lines = grid::lines(sevenEight, 4, Feel::straight, 0, 7);
    const std::vector<double> expected { 0, 1, 2, 3, 3.5, 4.5, 5.5, 6.5 };
    require(lines.size() == expected.size() && std::equal(lines.begin(), lines.end(), expected.begin(), near),
            "7/8 grid lines fall on every bar start");

    // A 3/4 change at beat 6: the triplet quarter restarts there.
    const std::vector<composer::meter::Change> change { {0, 4, 4}, {6, 3, 4} };
    require(near(grid::snap(change, 4, Feel::triplet, 6.7, grid::Rounding::nearest), 6.0 + 2.0 / 3.0),
            "Triplet targets restart at a mid-song meter change");
    require(near(grid::snap(change, grid::bar, Feel::straight, 7.4, grid::Rounding::nearest), 6.0),
            "Bar snaps to the 3/4 bar after the change");
}

static void checkGridSession(const juce::File& directory)
{
    composer::ProjectSession session(directory.getChildFile("Grid"));
    require(session.newComposition().wasOk(), "Reset grid fixture");
    require(session.gridSetting() == grid::Setting {}, "A new document is Fixed 1/16 straight");
    require(near(session.snapToGrid(1.1, 88), 1.0) && near(session.gridStep(0, 88), 0.25), "1/16 snaps on the song's beats");
    const grid::Setting setting { grid::Mode::automatic, 8, grid::Feel::triplet };
    session.setGridSetting(setting);
    session.setGridSetting({ grid::Mode::fixed, 3, grid::Feel::straight });
    require(session.gridSetting() == setting, "An unknown grid value is refused");
    require(!session.isModified(), "The grid is view state, not a document edit");
    session.setGridSetting({ grid::Mode::free });
    require(near(session.snapToGrid(1.1, 88), 1.1) && near(session.gridStep(0, 88), 0), "Free never snaps");
    session.setGridSetting(setting);

    const auto file = directory.getChildFile("Grid.composer");
    require(session.save(file).wasOk(), "Save a project with an Auto triplet grid");
    require(session.newComposition().wasOk() && session.gridSetting() == grid::Setting {}, "New document resets the grid");
    require(session.open(file).wasOk() && session.gridSetting() == setting, "Reopen restores the grid");

    // Auto in the piano roll follows the zoom and never changes the remembered note length.
    composer::PianoRoll roll(session);
    roll.setSize(900, 520);
    roll.refresh();
    roll.setGrid({ grid::Mode::fixed, 8, grid::Feel::straight });
    require(near(roll.proposedNoteLength(), 0.5), "A fixed value seeds Durata");
    roll.setGrid({ grid::Mode::automatic, 8, grid::Feel::straight });
    require(roll.gridValue() == 16, "Auto is 1/16 at the default zoom");
    for (int i = 0; i < 10; ++i) roll.zoom(1.25);
    require(roll.gridValue() == 64, "Zooming in makes Auto finer");
    for (int i = 0; i < 10; ++i) roll.zoom(1.0 / 1.25);
    require(roll.gridValue() == 8, "Zooming out makes Auto coarser");
    require(near(roll.proposedNoteLength(), 0.5), "Zoom in Auto keeps the remembered length");
}

static void checkGrid(const juce::File& directory)
{
    checkGridArithmetic();
    checkGridSession(directory);
    std::cout << "PASS: D39 adaptive grid\n";
}
