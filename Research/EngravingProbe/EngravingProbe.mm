// E10: engraving probe (Specs/E10-Engraving-Probe.md). Writes an orchestral fixture with the app's own MusicXML
// writer, lays it out with Verovio, and draws each SVG page with JUCE and with macOS to compare the two.
//   EngravingProbe <verovio data dir> <output dir> <Leipzig.ttf>
#import <Cocoa/Cocoa.h>
#import <CoreText/CoreText.h>
#include "MusicXml.h"
#include "c_wrapper.h"
#include <juce_gui_basics/juce_gui_basics.h>
// JUCE does not export its CoreGraphics context; these two headers are what it takes to use it.
#include <juce_core/native/juce_CFHelpers_mac.h>
#include <juce_graphics/native/juce_CoreGraphicsContext_mac.h>

using namespace composer;

namespace
{
constexpr int bars = 32;
constexpr double bar = 4.0;

musicxml::Part part(const juce::String& name, int base, int transposition, int firstBar, int lastBar, int perBar)
{
    musicxml::Part p;
    p.name = name;
    p.transposition = transposition;
    p.input.length = bars * bar;
    p.input.keys = { { 0, { transposition == 7 ? -1 : transposition == 2 ? 0 : -2, true } } };
    const int line[] { 0, 2, 3, 7, 5, 3, 2, -2 };
    int id = 0;
    for (int b = firstBar; b < lastBar; ++b)
        for (int n = 0; n < perBar; ++n)
            p.input.notes.push_back({ id++, b * bar + n * bar / perBar, bar / perBar, base + transposition + line[(b * 3 + n) % 8], 80 });
    p.dynamics = { { firstBar * bar, 0.0, 2 }, { (firstBar + 4) * bar, 2 * bar, 0 }, { (firstBar + 6) * bar, 0.0, 5 } };
    return p;
}

musicxml::Document fixture()
{
    musicxml::Document d;
    d.title = "Adagio";
    auto flute = part("Flute", 79, 0, 4, 24, 2);
    auto clarinet = part("Clarinet in Bb", 67, 2, 4, 28, 4);
    auto horn = part("Horn in F", 55, 7, 12, 28, 1);
    auto piano = part("Piano", 60, 0, 0, bars, 4);
    for (int b = 0; b < bars; ++b)
        piano.input.notes.push_back({ 1000 + b, b * bar, bar, 36 + (b % 4) * 2, 70 });
    auto violins1 = part("Violins I", 74, 0, 0, bars, 8);
    violins1.slurs = true;
    violins1.articulations = { { 0.0, "Legato" }, { 8 * bar, "Pizzicato" }, { 12 * bar, "Staccato" }, { 16 * bar, {} } };
    auto violins2 = part("Violins II", 67, 0, 0, bars, 3); // triplets
    auto viola = part("Viola", 60, 0, 0, bars, 2);
    auto cello = part("Cello", 48, 0, 0, bars, 1);
    d.parts = { flute, clarinet, horn, piano, violins1, violins2, viola, cello };
    d.tempos = { { 0.0, 66.0, false }, { 20 * bar, 66.0, true }, { 24 * bar, 54.0, false } };
    for (int b = 0; b < bars; b += 2)
        d.harmony.push_back({ b * bar, (b / 2) % 7, 0, -1, 0, "minor-seventh", "m7" });
    return d;
}

// What D120 adds on top of the D117 writer: front matter, family brackets, rehearsal marks, timecode and a
// forced break. Injected here to test that the engine honours them.
void decorate(juce::XmlElement& root)
{
    auto* list = root.getChildByName("part-list");
    const auto group = [list](int number, const juce::String& type, int before)
    {
        auto* g = new juce::XmlElement("part-group");
        g->setAttribute("type", type);
        g->setAttribute("number", number);
        if (type == "start")
        {
            g->createNewChildElement("group-symbol")->addTextElement("bracket");
            g->createNewChildElement("group-barline")->addTextElement("yes");
        }
        list->insertChildElement(g, before);
    };
    group(1, "start", 0);
    group(1, "stop", 4);  // after Flute, Clarinet, Horn
    group(2, "start", 6); // after Piano
    group(2, "stop", list->getNumChildElements());

    const auto credit = [&root](const juce::String& text, int x, int y, const juce::String& justify, int size)
    {
        auto* c = new juce::XmlElement("credit");
        c->setAttribute("page", 1);
        auto* words = c->createNewChildElement("credit-words");
        words->setAttribute("default-x", x);
        words->setAttribute("default-y", y);
        words->setAttribute("justify", justify);
        words->setAttribute("valign", "top");
        words->setAttribute("font-size", size);
        words->addTextElement(text);
        root.insertChildElement(c, 1);
    };
    credit("(c) 2026 [Composer] - [Footer]", 100, 60, "left", 8);
    credit("Orchestrated by [Arranger]", 100, 2700, "left", 10);
    credit("[Composer]", 2000, 2700, "right", 11);
    credit("[Subtitle]", 1050, 2780, "center", 12);
    credit("Adagio", 1050, 2880, "center", 24);

    auto* first = root.getChildByName("part");
    int number = 1;
    for (auto* measure : first->getChildWithTagNameIterator("measure"))
    {
        const auto direction = [measure](const char* type, const juce::String& text)
        {
            auto* d = new juce::XmlElement("direction");
            d->setAttribute("placement", "above");
            d->createNewChildElement("direction-type")->createNewChildElement(type)->addTextElement(text);
            measure->insertChildElement(d, measure->getChildByName("attributes") != nullptr ? 1 : 0);
        };
        if (number == 9) direction("rehearsal", "A");
        if (number == 25) direction("rehearsal", "B");
        if ((number - 1) % 4 == 0) direction("words", juce::String::formatted("%d  00:00:%02d:00", number, (number - 1) * 4 % 60));
        if (number == 5) // page 1 still has room: only a mode that honours page breaks moves bar 5 to page 2
        {
            auto* print = new juce::XmlElement("print");
            print->setAttribute("new-page", "yes");
            measure->prependChildElement(print);
        }
        ++number;
    }
}

bool save(const juce::Image& image, const juce::File& file)
{
    file.deleteFile();
    juce::FileOutputStream stream(file);
    return stream.openedOk() && juce::PNGImageFormat().writeImageToStream(image, stream);
}

// The page width in the options below, which is also the SVG viewBox. Pages are placed by it, not by their ink.
constexpr float pageUnits = 2100.0f;

// One page, drawn by JUCE twice: to a PNG for the screen preview and into the PDF through JUCE's own
// CoreGraphics context, which keeps paths and text vector.
bool draw(const juce::String& svg, const juce::File& png, CGContextRef pdf, CGRect page)
{
    const auto drawable = juce::Drawable::createFromSVGString(svg);
    if (drawable == nullptr) return false;
    juce::Image image(juce::Image::ARGB, 1240, 1754, true);
    {
        juce::Graphics g(image);
        g.fillAll(juce::Colours::white);
        drawable->draw(g, 1.0f, juce::AffineTransform::scale((float) image.getWidth() / pageUnits));
    }
    CGPDFContextBeginPage(pdf, nullptr);
    {
        juce::CoreGraphicsContext context(pdf, (float) page.size.height);
        juce::Graphics g(context);
        drawable->draw(g, 1.0f, juce::AffineTransform::scale((float) page.size.width / pageUnits));
    }
    CGPDFContextEndPage(pdf);
    png.deleteFile();
    juce::FileOutputStream stream(png);
    return stream.openedOk() && juce::PNGImageFormat().writeImageToStream(image, stream);
}

bool engrave(void* toolkit, const juce::String& name, const juce::String& xml, const juce::String& options, const juce::File& out)
{
    out.getChildFile(name + ".musicxml").replaceWithText(xml);
    const auto start = juce::Time::getMillisecondCounterHiRes();
    if (!vrvToolkit_setOptions(toolkit, options.toRawUTF8()) || !vrvToolkit_loadData(toolkit, xml.toRawUTF8())) return false;
    const int pages = vrvToolkit_getPageCount(toolkit);
    std::vector<juce::String> svg;
    for (int i = 1; i <= pages; ++i) svg.push_back(juce::String::fromUTF8(vrvToolkit_renderToSVG(toolkit, i, false)));
    const auto elapsed = juce::Time::getMillisecondCounterHiRes() - start;
    std::cout << name << ": " << pages << " pages, layout and SVG in " << elapsed << " ms\n" << vrvToolkit_getLog(toolkit);

    CGRect page = CGRectMake(0, 0, 595.3, 841.9); // A4 in points
    const auto url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:out.getChildFile(name + ".pdf").getFullPathName().toRawUTF8()]];
    CGContextRef pdf = CGPDFContextCreateWithURL((__bridge CFURLRef) url, &page, nullptr);
    bool drawn = true;
    for (int i = 0; i < pages; ++i)
    {
        const auto stem = name + "-" + juce::String(i + 1);
        out.getChildFile(stem + ".svg").replaceWithText(svg[(size_t) i]);
        drawn = draw(svg[(size_t) i], out.getChildFile(stem + ".png"), pdf, page) && drawn;
    }
    CGPDFContextClose(pdf);
    CGContextRelease(pdf);
    std::cout << "  drawn: " << (drawn ? "yes" : "no") << ", PDF "
              << out.getChildFile(name + ".pdf").getSize() << " bytes\n";
    return pages > 0 && drawn;
}
}

int main(int argc, char** argv)
{
    if (argc < 4) { std::cerr << "usage: EngravingProbe <verovio data dir> <output dir> <Leipzig.ttf>\n"; return 2; }
    // Music glyphs inside running text (the tempo's note) name the font by family: register it for this process.
    CTFontManagerRegisterFontsForURL((__bridge CFURLRef) [NSURL fileURLWithPath:[NSString stringWithUTF8String:argv[3]]],
                                     kCTFontManagerScopeProcess, nullptr);
    juce::ScopedJuceInitialiser_GUI juceRuntime;
    const juce::File out { juce::String::fromUTF8(argv[2]) };
    out.createDirectory();
    void* toolkit = vrvToolkit_constructorResourcePath(argv[1]);

    // A4 in tenths of a millimetre; unit 6 is a 4.8 mm staff.
    const juce::String options = R"({"pageWidth":2100,"pageHeight":2970,"pageMarginLeft":120,"pageMarginRight":120,)"
        R"("pageMarginTop":100,"pageMarginBottom":100,"unit":6,"scale":100,"breaks":"auto","condense":"none",)"
        R"("header":"auto","footer":"encoded","svgViewBox":true,"mnumInterval":0})";

    auto score = juce::parseXML(musicxml::write(fixture()));
    decorate(*score);
    bool ok = engrave(toolkit, "score", score->toString(), options, out);
    // One encoded break in "line" mode: every other break is lost and the systems are crushed.
    ok = engrave(toolkit, "one-break-line", score->toString(), options.replace("\"breaks\":\"auto\"", "\"breaks\":\"line\""), out) && ok;

    // Layout rules. "Four bars per system": the breaks are written by Clef, pages stay automatic.
    auto fixed = juce::parseXML(musicxml::write(fixture()));
    decorate(*fixed);
    {
        int number = 1;
        for (auto* measure : fixed->getChildByName("part")->getChildWithTagNameIterator("measure"))
        {
            if (number > 1 && (number - 1) % 4 == 0 && measure->getChildByName("print") == nullptr)
            {
                auto* print = new juce::XmlElement("print");
                print->setAttribute("new-system", "yes");
                measure->prependChildElement(print);
            }
            ++number;
        }
    }
    ok = engrave(toolkit, "fixed-line", fixed->toString(), options.replace("\"breaks\":\"auto\"", "\"breaks\":\"line\""), out) && ok;
    // The one forced page break of `score`, with everything else left to the engine.
    ok = engrave(toolkit, "forced-smart", score->toString(), options.replace("\"breaks\":\"auto\"", "\"breaks\":\"smart\""), out) && ok;

    // A forced page break (bar 5): Clef writes every system and page break, and the engine only follows them.
    {
        auto all = juce::parseXML(fixed->toString());
        int number = 1;
        for (auto* measure : all->getChildByName("part")->getChildWithTagNameIterator("measure"))
        {
            if (number == 13 || number == 21 || number == 29)
                if (auto* print = measure->getChildByName("print")) print->setAttribute("new-page", "yes");
            ++number;
        }
        ok = engrave(toolkit, "forced-encoded", all->toString(), options.replace("\"breaks\":\"auto\"", "\"breaks\":\"encoded\""), out) && ok;
    }

    // One part: its empty bars must become a multi-bar rest.
    auto full = fixture();
    musicxml::Document horn;
    horn.title = full.title;
    horn.tempos = full.tempos;
    horn.parts = { full.parts[2] };
    auto part = juce::parseXML(musicxml::write(horn));
    auto* measure = part->getChildByName("part")->getChildByName("measure");
    auto* attributes = measure->getChildByName("attributes");
    auto* style = attributes->createNewChildElement("measure-style");
    style->createNewChildElement("multiple-rest")->addTextElement("12");
    ok = engrave(toolkit, "horn", part->toString(), options.replace("\"unit\":6", "\"unit\":9"), out) && ok;

    vrvToolkit_destructor(toolkit);
    return ok ? 0 : 1;
}
