// D120: the engraving dependency. A score written by the app's MusicXML writer is laid out by Verovio with the data
// the app ships, so a missing resource or an incompatible revision fails here and not in front of the composer.
#include "MusicXml.h"
#include <c_wrapper.h>
#include <juce_core/juce_core.h>
#include <iostream>

int main()
{
    composer::musicxml::Document document;
    document.title = "Engraving";
    composer::musicxml::Part part;
    part.name = "Violins";
    part.input.length = 8;
    for (int i = 0; i < 8; ++i) part.input.notes.push_back({ i, (double) i, 1.0, 72 + i, 80 });
    part.dynamics = { { 0, 0, 3 } };
    document.parts = { part };
    document.tempos = { { 0, 90, false } };

    const auto fail = [](const juce::String& what) { std::cerr << what << "\n"; return 1; };
    void* toolkit = vrvToolkit_constructorResourcePath(VEROVIO_RESOURCES);
    if (!vrvToolkit_loadData(toolkit, composer::musicxml::write(document).toRawUTF8()))
        return fail(juce::String("Verovio refused the score: ") + vrvToolkit_getLog(toolkit));
    const auto pages = vrvToolkit_getPageCount(toolkit);
    const auto svg = juce::String::fromUTF8(vrvToolkit_renderToSVG(toolkit, 1, false));
    const auto log = juce::String::fromUTF8(vrvToolkit_getLog(toolkit));
    vrvToolkit_destructor(toolkit);
    if (pages != 1) return fail("Expected one page, got " + juce::String(pages));
    if (!svg.contains("class=\"system\"") || !svg.contains("Violins")) return fail("The page holds no system of the part");
    if (log.contains("could not be loaded")) return fail("Missing engraving data: " + log);
    return 0;
}
