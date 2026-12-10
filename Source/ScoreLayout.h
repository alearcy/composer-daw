#pragma once

// E06: places a transcribed score on the piano roll's time axis. Pixel positions only, from Bravura's metadata (SMuFL
// anchors and bounding boxes); painting is the GUI's job. Needs juce_core for the metadata JSON, nothing graphical.

#include "ScoreTranscription.h"

#include <juce_core/juce_core.h>

#include <map>
#include <optional>
#include <string>

namespace score
{
struct GlyphBox
{
    float left = 0, bottom = 0, right = 0, top = 0; // Staff spaces, y up (SMuFL).
};

struct Metrics
{
    float staffLineThickness = 0.13f, stemThickness = 0.12f, beamThickness = 0.5f, beamSpacing = 0.25f,
          legerLineThickness = 0.16f, legerLineExtension = 0.4f, thinBarlineThickness = 0.16f,
          tieMidpointThickness = 0.22f, tupletBracketThickness = 0.16f;
    std::map<std::string, GlyphBox> boxes;
    std::map<std::string, std::pair<float, float>> anchors; // "glyph/anchor" → (x, y) in staff spaces, y up.
    std::map<std::string, float> advances;

    static std::optional<Metrics> load(const juce::File& bravuraJson);
    static std::optional<Metrics> parse(const juce::String& bravuraJson);
    GlyphBox box(const std::string& glyph) const;
    std::pair<float, float> anchor(const std::string& glyph, const std::string& name) const;
};

struct View
{
    double pixelsPerQuarter = 80.0;
    double originX = 0.0;     // x of quarter 0.
    float staffSpace = 8.0f;  // The approved mockup's staff space.
    float top = 0.0f;
    double visibleLeft = -1e9, visibleRight = 1e9; // Bars outside are skipped.
    double timeX(double quarters) const { return originX + quarters * pixelsPerQuarter; }
};

enum class Role { staffLine, barLine, ledger, ink };

struct Item
{
    enum class Kind { glyph, line, beam, tie } kind = Kind::glyph;
    Role role = Role::ink;
    char32_t glyph = 0;
    float x = 0, y = 0, x2 = 0, y2 = 0; // A glyph's origin; a line's or beam's ends (a beam's upper edge).
    float thickness = 0;                // A beam's height; a tie's bulge (signed: negative bows up).
    int sources = -1;                   // Index into Layout::sources: notes whose state colours this item.
};

struct HeadHit
{
    float x = 0, y = 0, width = 0, height = 0;
    int sourceId = -1;
};

struct StaffPlace
{
    float top = 0, bottom = 0; // The top and bottom staff lines.
    Clef clef = Clef::treble;
};

struct Layout
{
    std::vector<Item> items;
    std::vector<std::vector<int>> sources;
    std::vector<HeadHit> heads;
    std::vector<StaffPlace> staves;
    float height = 0;
};

Layout layoutScore(const Score&, const Metrics&, const View&);

// The sticky header: clef, key signature and the meter in force at `quarter`, from x = 0. Returns its width.
float layoutHeader(const Score&, const Metrics&, const View&, double quarter, std::vector<Item>& out);

// SMuFL code points of the glyphs used.
namespace glyphs
{
inline constexpr char32_t gClef = 0xE050, cClef = 0xE05C, fClef = 0xE062, percussionClef = 0xE069,
    ottavaAlta = 0xE511, quindicesimaAlta = 0xE515, ottavaBassaVb = 0xE51C, timeSig0 = 0xE080, noteheadWhole = 0xE0A2,
    noteheadHalf = 0xE0A3, noteheadBlack = 0xE0A4, augmentationDot = 0xE1E7, flag8thUp = 0xE240,
    flag8thDown = 0xE241, accidentalFlat = 0xE260, accidentalNatural = 0xE261, accidentalSharp = 0xE262,
    accidentalDoubleSharp = 0xE263, accidentalDoubleFlat = 0xE264, restWhole = 0xE4E3, restHalf = 0xE4E4,
    restQuarter = 0xE4E5, rest8th = 0xE4E6, tuplet0 = 0xE880;
}
}
