#include "ScoreEngraver.h"
#include <c_wrapper.h>

namespace composer::print
{
namespace
{
constexpr int runningHead = 70, footerHeight = 60; // Page units kept above and below the music on every page.

juce::File resources()
{
    const auto bundled = juce::File::getSpecialLocation(juce::File::currentApplicationFile).getChildFile("Contents/Resources/verovio");
    if (bundled.isDirectory()) return bundled;
#ifdef VEROVIO_RESOURCES
    return juce::File(VEROVIO_RESOURCES); // Test programs are not bundles.
#else
    return bundled;
#endif
}

// Verovio keeps process-wide state: one layout at a time.
juce::CriticalSection engraverLock;

struct Toolkit
{
    Toolkit() : handle(vrvToolkit_constructorResourcePath(resources().getFullPathName().toRawUTF8())) {}
    ~Toolkit() { vrvToolkit_destructor(handle); }
    void* handle;
};

struct Pass
{
    std::vector<EngravedPage> pages;
    std::vector<int> bars, systemStarts, pageStarts; // In reading order.
};

// The bars of each system and where they sit, read from the page's own staff lines.
void readPage(const juce::String& svg, float pageWidth, Pass& pass)
{
    EngravedPage page;
    page.svg = svg;
    const auto root = juce::parseXML(svg);
    const auto* inner = root != nullptr ? root->getChildByName("svg") : nullptr;
    if (inner == nullptr) { pass.pages.push_back(std::move(page)); return; }
    const auto viewBox = juce::StringArray::fromTokens(inner->getStringAttribute("viewBox"), " ", {});
    const auto scale = viewBox.size() == 4 && viewBox[2].getFloatValue() > 0 ? pageWidth / viewBox[2].getFloatValue() : 0.1f;
    juce::Point<float> offset;
    bool firstOnPage = true;

    std::function<void(const juce::XmlElement&, juce::Rectangle<float>*, bool*)> visit =
        [&](const juce::XmlElement& element, juce::Rectangle<float>* bar, bool* firstInSystem)
    {
        const auto type = element.getStringAttribute("class").upToFirstOccurrenceOf(" ", false, false);
        if (type == "page-margin")
        {
            const auto move = element.getStringAttribute("transform").fromFirstOccurrenceOf("translate(", false, false);
            offset = { move.getFloatValue(), move.fromFirstOccurrenceOf(",", false, false).getFloatValue() };
        }
        bool opens = true;
        if (type == "system") firstInSystem = &opens;
        juce::Rectangle<float> area;
        const bool measure = type == "measure" && element.hasAttribute("data-n");
        if (measure) bar = &area;
        if (type == "staff" && bar != nullptr)
            for (const auto* line : element.getChildWithTagNameIterator("path"))
            {
                const auto points = juce::StringArray::fromTokens(line->getStringAttribute("d"), "ML ", {});
                juce::Array<float> values;
                for (const auto& point : points)
                    if (point.isNotEmpty()) values.add(point.getFloatValue());
                if (values.size() != 4) continue;
                const juce::Rectangle<float> found((values[0] + offset.x) * scale, (values[1] + offset.y) * scale,
                                                   (values[2] - values[0]) * scale, juce::jmax(1.0f, (values[3] - values[1]) * scale));
                *bar = bar->isEmpty() ? found : bar->getUnion(found);
            }
        for (const auto* child : element.getChildIterator()) visit(*child, bar, firstInSystem);
        if (!measure) return;
        const auto number = element.getIntAttribute("data-n");
        page.bars.push_back({ number, area });
        pass.bars.push_back(number);
        if (firstInSystem != nullptr && *firstInSystem) { pass.systemStarts.push_back(number); *firstInSystem = false; }
        if (firstOnPage) { pass.pageStarts.push_back(number); firstOnPage = false; }
    };
    visit(*inner, nullptr, nullptr);
    pass.pages.push_back(std::move(page));
}

// Makes a page ready to draw. On std::string: juce::String's search and replace are quadratic on text this long.
juce::String drawable(std::string svg)
{
    // Verovio wraps its texts in a zero-sized font, which JUCE refuses; one unit is a thousandth of the page.
    const std::string zero = "font-size=\"0px\"";
    for (auto at = svg.find(zero); at != std::string::npos; at = svg.find(zero, at + zero.size()))
        svg[at + zero.size() - 4] = '1';

    // The header only reserves room for the title block Clef draws.
    const auto marker = svg.find("class=\"pgHead");
    const auto start = marker == std::string::npos ? marker : svg.rfind("<g", marker);
    int depth = 0;
    for (auto at = start; at != std::string::npos;)
    {
        const auto open = svg.find("<g", at), close = svg.find("</g>", at);
        if (close == std::string::npos) break;
        if (open < close)
        {
            const auto end = svg.find('>', open);
            if (end == std::string::npos) break;
            if (svg[end - 1] != '/') ++depth;
            at = end + 1;
        }
        else
        {
            at = close + 4;
            if (--depth == 0) { svg.erase(start, at - start); break; }
        }
    }
    return juce::String::fromUTF8(svg.data(), static_cast<int>(svg.size()));
}

int bottomMargin(const Page& page) { return juce::jmin(500, page.margin * 10 + footerHeight); }

bool lay(Pass& pass, const musicxml::Document& document, const Page& page, const char* breaks)
{
    Toolkit toolkit;
    auto* options = new juce::DynamicObject();
    options->setProperty("pageWidth", page.width());
    options->setProperty("pageHeight", page.height());
    options->setProperty("pageMarginLeft", page.margin * 10);
    options->setProperty("pageMarginRight", page.margin * 10);
    options->setProperty("pageMarginTop", juce::jmin(500, page.margin * 10 + runningHead));
    options->setProperty("pageMarginBottom", bottomMargin(page));
    options->setProperty("unit", page.staff * 10.0 / 8.0);
    options->setProperty("breaks", breaks);
    options->setProperty("condense", document.hideEmptyStaves ? "auto" : "none");
    options->setProperty("condenseFirstPage", document.hideOnFirstSystem);
    options->setProperty("header", document.headerLines > 0 ? "encoded" : "none");
    options->setProperty("footer", "none");
    options->setProperty("svgViewBox", true);
    options->setProperty("svgAdditionalAttribute", juce::Array<juce::var> { "measure@n" });
    const auto json = juce::JSON::toString(juce::var(options), true);
    if (!vrvToolkit_setOptions(toolkit.handle, json.toRawUTF8())
        || !vrvToolkit_loadData(toolkit.handle, musicxml::write(document).toRawUTF8()))
        return false;
    pass = {};
    const auto count = vrvToolkit_getPageCount(toolkit.handle);
    for (int i = 1; i <= count; ++i)
        readPage(juce::String::fromUTF8(vrvToolkit_renderToSVG(toolkit.handle, i, false)), static_cast<float>(page.width()), pass);
    return count > 0;
}

// Flows each stretch between forced breaks and returns where its systems or pages start.
bool flow(std::set<int>& starts, const musicxml::Document& document, const Page& page, const char* breaks,
          const std::vector<int>& bars, const std::set<int>& forced, std::vector<int> Pass::*found)
{
    size_t first = 0;
    for (size_t i = 1; i <= bars.size(); ++i)
    {
        if (i < bars.size() && forced.count(bars[i]) == 0) continue;
        // A document of its own: Verovio's measure selection aborts under encoded breaks.
        auto stretch = document;
        stretch.fromBar = bars[first];
        stretch.toBar = i < bars.size() ? bars[i] - 1 : 0;
        Pass pass;
        if (!lay(pass, stretch, page, breaks)) return false;
        starts.insert((pass.*found).begin(), (pass.*found).end());
        if (first > 0) starts.insert(bars[first]);
        first = i;
    }
    starts.erase(bars.front());
    return true;
}
}

namespace
{
// 1 when every system stays above the footer, else the share of its height the worst page has room for.
double fit(const Engraved& engraved, const Page& page)
{
    const auto limit = static_cast<float>(engraved.height - bottomMargin(page));
    double result = 1.0;
    for (const auto& engravedPage : engraved.pages)
    {
        juce::Rectangle<float> music;
        for (const auto& bar : engravedPage.bars)
            music = music.isEmpty() ? bar.area : music.getUnion(bar.area);
        if (music.getBottom() > limit + 10.0f && music.getHeight() > 0)
            result = juce::jmin(result, juce::jmax(0.0, static_cast<double>((limit - music.getY()) / music.getHeight())));
    }
    return result;
}

Engraved engraveAt(Source source, const Page& page, const Breaks& breaks, int titleHeight)
{
    Engraved result;
    result.width = page.width();
    result.height = page.height();
    auto& document = source.document;
    if (document.parts.empty())
    {
        result.error = "There is nothing to print: tick an instrument with notes in the range.";
        return result;
    }
    const auto fail = [&result]
    {
        result.error = "The score could not be laid out.";
        return result;
    };

    const auto unit = page.staff * 10.0 / 8.0;
    const auto room = titleHeight - runningHead;
    // Verovio gives one blank line 5.95 units and each further one 3.95.
    document.headerLines = room > 0 ? 1 + juce::jmax(0, juce::roundToInt(std::ceil((room / unit - 5.95) / 3.95))) : 0;

    auto forcedPage = breaks.page, forcedSystem = breaks.system;
    forcedSystem.insert(forcedPage.begin(), forcedPage.end());
    // Written before the first pass, which ignores them, so that no multi-bar rest runs across one.
    document.systemBreaks = forcedSystem;
    document.pageBreaks = forcedPage;

    Pass pass;
    if (!lay(pass, document, page, "auto") || pass.bars.empty()) return fail();
    const auto bars = pass.bars;
    const auto keep = [&bars](std::set<int>& set)
    {
        std::erase_if(set, [&bars](int bar) { return bar == bars.front() || std::find(bars.begin(), bars.end(), bar) == bars.end(); });
    };
    keep(forcedPage);
    keep(forcedSystem);

    if (page.barsPerSystem > 0 || !forcedSystem.empty() || !source.timecodes.empty())
    {
        std::set<int> systems;
        if (page.barsPerSystem > 0)
        {
            int count = 0;
            for (const auto bar : bars)
            {
                if (count > 0 && (forcedSystem.count(bar) != 0 || count == page.barsPerSystem))
                {
                    systems.insert(bar);
                    count = 0;
                }
                ++count;
            }
        }
        else if (forcedSystem.empty())
        {
            systems.insert(pass.systemStarts.begin(), pass.systemStarts.end());
            systems.erase(bars.front());
        }
        else if (!flow(systems, document, page, "auto", bars, forcedSystem, &Pass::systemStarts))
            return fail();

        document.systemBreaks = systems;
        document.pageBreaks.clear();
        auto starts = systems;
        starts.insert(bars.front());
        for (const auto bar : starts)
            if (const auto found = source.timecodes.find(bar); found != source.timecodes.end())
                document.barTexts[bar] = found->second;

        if (forcedPage.empty())
        {
            if (!lay(pass, document, page, "line")) return fail();
        }
        else
        {
            std::set<int> pages;
            if (!flow(pages, document, page, "line", bars, forcedPage, &Pass::pageStarts)) return fail();
            document.pageBreaks = pages;
            if (!lay(pass, document, page, "encoded")) return fail();
        }
    }
    result.pages = std::move(pass.pages);
    for (auto& engraved : result.pages)
        engraved.svg = drawable(engraved.svg.toStdString());
    return result;
}
}

Engraved engrave(Source source, const Page& page, const Breaks& breaks, int titleHeight)
{
    const juce::ScopedLock lock(engraverLock);
    auto sized = page;
    const auto shrunk = [&](const Source& music, const Breaks& forced)
    {
        for (;;)
        {
            auto result = engraveAt(music, sized, forced, titleHeight);
            result.staff = sized.staff;
            const auto room = result.error.isEmpty() ? fit(result, sized) : 1.0;
            result.overflow = room < 1.0;
            if (!result.overflow || sized.staff <= smallestStaff) return result;
            // Rounded down to a tenth, so every try is smaller than the one before.
            sized.staff = juce::jmax(smallestStaff, std::floor(sized.staff * room * 10.0) / 10.0);
        }
    };
    // Every system has the same staves: two bars find the size without laying out the whole piece twice.
    auto trial = source;
    trial.document.fromBar = trial.document.firstBar;
    trial.document.toBar = trial.document.firstBar + 1;
    trial.timecodes.clear();
    if (source.document.hideEmptyStaves)
    {
        // Systems differ, so only the whole piece gives the size. The first one keeps every staff if they all fit.
        trial.document.hideEmptyStaves = false;
        const auto roster = engraveAt(trial, sized, {}, titleHeight);
        source.document.hideOnFirstSystem = roster.error.isEmpty() && fit(roster, sized) < 1.0;
    }
    else
        shrunk(trial, {});
    return shrunk(source, breaks);
}

int titleBlockHeight(const Settings& s, int instrument)
{
    int height = 0;
    if (instrument >= 0 || s.cue.isNotEmpty() || (s.dateOnFirstPage && s.date.isNotEmpty())) height += 60;
    if (s.title.isNotEmpty()) height += 110;
    if (s.subtitle.isNotEmpty()) height += 60;
    if (s.composer.isNotEmpty() || s.arranger.isNotEmpty()) height += 55;
    return height > 0 ? height + 40 : 0;
}

ScorePages::ScorePages(const Engraved& engraved, const Settings& source, int instrument)
    : width(engraved.width), height(engraved.height)
{
    static const bool registered = [] { registerEngravingFont(resources().getChildFile("Leipzig.ttf")); return true; }();
    juce::ignoreUnused(registered);
    setTexts(source, instrument);
    for (const auto& page : engraved.pages)
    {
        svgs.push_back(page.svg);
        areas.push_back(page.bars);
    }
    drawings.resize(svgs.size());
}

void ScorePages::setTexts(const Settings& source, int instrument)
{
    settings = source;
    margin = (instrument >= 0 ? settings.parts : settings.score).margin * 10;
    partName = instrument >= 0 && instrument < static_cast<int>(settings.instruments.size())
                   ? settings.instruments[static_cast<size_t>(instrument)].name : juce::String();
}

void ScorePages::draw(juce::Graphics& g, int page, juce::Rectangle<float> area) const
{
    if (page < 0 || page >= count()) return;
    const juce::Graphics::ScopedSaveState state(g);
    g.addTransform(juce::AffineTransform::scale(area.getWidth() / static_cast<float>(width)).translated(area.getX(), area.getY()));
    // Built when first drawn: all the pages of an orchestral score at once would stall the window for seconds.
    auto& drawing = drawings[static_cast<size_t>(page)];
    if (drawing == nullptr) drawing = juce::Drawable::createFromSVGString(svgs[static_cast<size_t>(page)]);
    if (drawing != nullptr) drawing->draw(g, 1.0f);
    drawFurniture(g, page);
}

void ScorePages::drawFurniture(juce::Graphics& g, int page) const
{
    const auto text = [&g](const juce::String& words, juce::Rectangle<int> box, float size, int style, juce::Justification place)
    {
        if (words.isEmpty()) return;
        g.setFont(juce::FontOptions("Times New Roman", size, style));
        g.drawText(words, box, place, true);
    };
    g.setColour(juce::Colours::black);
    const auto inside = juce::Rectangle<int>(width, height).reduced(margin);
    if (page == 0)
    {
        auto block = inside;
        const auto date = settings.dateOnFirstPage ? settings.date : juce::String();
        if (partName.isNotEmpty() || settings.cue.isNotEmpty() || date.isNotEmpty())
        {
            auto row = block.removeFromTop(60);
            text(date, row, 36.0f, juce::Font::plain, juce::Justification::centredRight);
            text(partName.isNotEmpty() ? partName : settings.cue, row, 44.0f, juce::Font::bold, juce::Justification::centredLeft);
            if (partName.isNotEmpty()) text(settings.cue, row, 36.0f, juce::Font::plain, juce::Justification::centred);
        }
        if (settings.title.isNotEmpty())
            text(settings.title, block.removeFromTop(110), 88.0f, juce::Font::bold, juce::Justification::centred);
        if (settings.subtitle.isNotEmpty())
            text(settings.subtitle, block.removeFromTop(60), 46.0f, juce::Font::italic, juce::Justification::centred);
        auto people = block.removeFromTop(55);
        text(settings.arranger, people, 38.0f, juce::Font::plain, juce::Justification::centredLeft);
        text(settings.composer, people, 38.0f, juce::Font::plain, juce::Justification::centredRight);
    }
    else
    {
        auto head = inside.withHeight(45);
        juce::StringArray names { settings.title, partName };
        names.removeEmptyStrings();
        text(names.joinIntoString(juce::String::fromUTF8(" \xe2\x80\x94 ")), head, 32.0f, juce::Font::italic, juce::Justification::centred);
    }
    auto foot = inside.withTop(inside.getBottom() - 40);
    if (page == 0) text(settings.copyright, foot, 28.0f, juce::Font::plain, juce::Justification::centredLeft);
    text(settings.footer, foot, 28.0f, juce::Font::plain, juce::Justification::centred);
    if (settings.pageNumbers) text(juce::String(page + 1), foot, 32.0f, juce::Font::plain, juce::Justification::centredRight);
}
}
