#pragma once
// D120: engraves a printed document with Verovio, draws its pages, writes the PDF and prints it. engrave() may run
// off the message thread; everything else belongs to the message thread.
#include "ScorePrintSettings.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace composer::print
{
struct EngravedBar
{
    int bar = 0;
    juce::Rectangle<float> area; // Page units: tenths of a millimetre.
};
struct EngravedPage
{
    juce::String svg;
    std::vector<EngravedBar> bars;
};
struct Engraved
{
    int width = 2100, height = 2970; // Page units.
    std::vector<EngravedPage> pages;
    juce::String error;
    double staff = 0;      // Millimetres, as engraved: smaller than asked when a system would not fit the page.
    bool overflow = false; // A system runs off the page even at the smallest staff.
};
constexpr double smallestStaff = 3.6; // Millimetres: Verovio's smallest unit.

// Everything engrave() reads: while it is unchanged, the pages stand and only Clef's own texts are redrawn.
struct Request
{
    Source source;
    Page page;
    Breaks breaks;
    int titleHeight = 0;
    bool operator==(const Request&) const = default;
};

// The room the title block takes on the first page, in page units.
int titleBlockHeight(const Settings&, int instrument);
Engraved engrave(Source, const Page&, const Breaks&, int titleHeight);

// The engraved pages ready to draw, with the title block, running head, footer and page numbers.
class ScorePages
{
public:
    ScorePages() = default;
    ScorePages(const Engraved&, const Settings&, int instrument);
    // New title block, running head, footer and page numbers on the same engraved pages.
    void setTexts(const Settings&, int instrument);
    int count() const { return static_cast<int>(drawings.size()); }
    int pageWidth() const { return width; }
    int pageHeight() const { return height; }
    // Draws one page, white paper not included, scaled to the width of `area`.
    void draw(juce::Graphics&, int page, juce::Rectangle<float> area) const;
    const std::vector<EngravedBar>& bars(int page) const { return areas[static_cast<size_t>(page)]; }

private:
    void drawFurniture(juce::Graphics&, int page) const;
    std::vector<juce::String> svgs;
    mutable std::vector<std::unique_ptr<juce::Drawable>> drawings;
    std::vector<std::vector<EngravedBar>> areas;
    Settings settings;
    juce::String partName;
    int width = 2100, height = 2970, margin = 120;
};

// ScorePdf.mm
void registerEngravingFont(const juce::File&);
juce::Result writePdf(const ScorePages&, const juce::File&); // Whole or not at all.
juce::Result printPdf(const juce::File&, int pageWidth, int pageHeight);
}
