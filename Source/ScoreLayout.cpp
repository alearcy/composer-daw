#include "ScoreLayout.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>

namespace score
{
namespace
{
std::string nameOf(char32_t g)
{
    switch (g)
    {
        case glyphs::gClef: return "gClef";
        case glyphs::fClef: return "fClef";
        case glyphs::cClef: return "cClef";
        case glyphs::percussionClef: return "unpitchedPercussionClef1";
        case glyphs::ottavaAlta: return "ottavaAlta";
        case glyphs::quindicesimaAlta: return "quindicesimaAlta";
        case glyphs::ottavaBassaVb: return "ottavaBassaVb";
        case glyphs::noteheadWhole: return "noteheadWhole";
        case glyphs::noteheadHalf: return "noteheadHalf";
        case glyphs::noteheadBlack: return "noteheadBlack";
        case glyphs::augmentationDot: return "augmentationDot";
        case glyphs::accidentalFlat: return "accidentalFlat";
        case glyphs::accidentalNatural: return "accidentalNatural";
        case glyphs::accidentalSharp: return "accidentalSharp";
        case glyphs::accidentalDoubleSharp: return "accidentalDoubleSharp";
        case glyphs::accidentalDoubleFlat: return "accidentalDoubleFlat";
        case glyphs::restWhole: return "restWhole";
        case glyphs::restHalf: return "restHalf";
        case glyphs::restQuarter: return "restQuarter";
        case glyphs::rest8th: return "rest8th";
        case glyphs::rest8th + 1: return "rest16th";
        case glyphs::rest8th + 2: return "rest32nd";
        case glyphs::rest8th + 3: return "rest64th";
        case glyphs::flag8thUp: return "flag8thUp";
        case glyphs::flag8thDown: return "flag8thDown";
        case glyphs::flag8thUp + 2: return "flag16thUp";
        case glyphs::flag8thDown + 2: return "flag16thDown";
        case glyphs::flag8thUp + 4: return "flag32ndUp";
        case glyphs::flag8thDown + 4: return "flag32ndDown";
        case glyphs::flag8thUp + 6: return "flag64thUp";
        case glyphs::flag8thDown + 6: return "flag64thDown";
        default: break;
    }
    if (g >= glyphs::timeSig0 && g <= glyphs::timeSig0 + 9)
        return "timeSig" + std::to_string(int(g - glyphs::timeSig0));
    if (g >= glyphs::tuplet0 && g <= glyphs::tuplet0 + 9)
        return "tuplet" + std::to_string(int(g - glyphs::tuplet0));
    return {};
}

int beamsOf(int value) { return value >= 64 ? 4 : value >= 32 ? 3 : value >= 16 ? 2 : value >= 8 ? 1 : 0; }

char32_t accidentalGlyph(int alter)
{
    switch (alter)
    {
        case -2: return glyphs::accidentalDoubleFlat;
        case -1: return glyphs::accidentalFlat;
        case 1: return glyphs::accidentalSharp;
        case 2: return glyphs::accidentalDoubleSharp;
        default: return glyphs::accidentalNatural;
    }
}

char32_t restGlyph(int value)
{
    switch (value)
    {
        case 1: return glyphs::restWhole;
        case 2: return glyphs::restHalf;
        case 4: return glyphs::restQuarter;
        case 8: return glyphs::rest8th;
        case 16: return glyphs::rest8th + 1;
        case 32: return glyphs::rest8th + 2;
        default: return glyphs::rest8th + 3;
    }
}

// Each staff gets room for its highest and lowest written notes, at least 7 spaces above and below.
std::vector<StaffPlace> placeStaves(const Score& score, const View& view, float& height)
{
    const float sp = view.staffSpace;
    std::vector<StaffPlace> places;
    float top = view.top;
    for (const auto& staff : score.staves)
    {
        // The two staves of a grand staff stand closer than two tracks do.
        const float aboveRoom = places.empty() ? 7.0f : 4.0f, belowRoom = places.size() + 1 < score.staves.size() ? 4.0f : 7.0f;
        int high = 8, low = 0;
        for (const auto& bar : staff.bars)
            for (const auto& v : bar.voices)
                for (const auto& e : v.events)
                    for (const auto& h : e.heads)
                    {
                        const int p = staffPosition(h.pitch, staff.clef, e.ottava);
                        high = std::max(high, p);
                        low = std::min(low, p);
                    }
        const float above = std::max(aboveRoom, float(high - 8) * 0.5f + 2.0f + (aboveRoom > 4.0f ? 3.0f : 0.0f)) * sp;
        const float below = std::max(belowRoom, float(-low) * 0.5f + 2.0f + (belowRoom > 4.0f ? 3.0f : 0.0f)) * sp;
        places.push_back({ top + above, top + above + 4.0f * sp, staff.clef });
        top += above + 4.0f * sp + below;
    }
    height = top - view.top;
    return places;
}

void staffLines(const StaffPlace& st, float sp, std::function<void(float)> draw)
{
    for (int k = 0; k < 5; ++k)
        if (st.clef != Clef::rhythm || k == 2)
            draw(st.top + float(k) * sp);
}

struct TieEnd
{
    float x = 0, right = 0, y = 0;
    bool stemUp = true, toNext = false;
};

struct Builder
{
    const Score& score;
    const Metrics& metrics;
    const View& view;
    Layout& out;
    float sp;
    std::map<std::pair<int, int>, std::vector<TieEnd>> ties; // (staff, sourceId) → heads in time order.
    struct OttavaSpan
    {
        int shift = 0;
        float x1 = 0, x2 = 0, extreme = 0;
    };
    std::map<std::pair<int, int>, std::vector<OttavaSpan>> ottavas; // (staff, voice) → events in time order.

    float y(const StaffPlace& st, int position) const { return st.bottom - float(position) * sp * 0.5f; }

    void glyph(char32_t g, float x, float yy, int sources = -1)
    {
        Item i;
        i.kind = Item::Kind::glyph;
        i.glyph = g;
        i.x = x;
        i.y = yy;
        i.sources = sources;
        out.items.push_back(i);
    }

    void line(Role role, float x1, float y1, float x2, float y2, float thickness, int sources = -1)
    {
        Item i;
        i.kind = Item::Kind::line;
        i.role = role;
        i.x = x1;
        i.y = y1;
        i.x2 = x2;
        i.y2 = y2;
        i.thickness = thickness;
        i.sources = sources;
        out.items.push_back(i);
    }

    float width(char32_t g) const
    {
        const auto b = metrics.box(nameOf(g));
        return (b.right - b.left) * sp;
    }

    void timeSignature(int numerator, int denominator, float right, const StaffPlace& st)
    {
        auto digits = [&](int n) {
            std::vector<char32_t> d;
            for (char c : std::to_string(n))
                d.push_back(glyphs::timeSig0 + char32_t(c - '0'));
            return d;
        };
        auto top = digits(numerator), bottom = digits(denominator);
        auto span = [&](const std::vector<char32_t>& d) {
            float w = 0;
            for (auto g : d)
                w += width(g);
            return w;
        };
        const float w = std::max(span(top), span(bottom));
        auto put = [&](const std::vector<char32_t>& d, int position) {
            float x = right - w + (w - span(d)) / 2;
            for (auto g : d)
            {
                glyph(g, x, y(st, position));
                x += width(g);
            }
        };
        put(top, 6);
        put(bottom, 2);
    }

    struct Stem
    {
        size_t event = 0;
        float x = 0, base = 0, tip = 0;
        bool up = true;
        int beams = 0;
        int sources = -1;
    };

    void voice(size_t staffIndex, size_t barIndex, const Voice& v, const Voice* other)
    {
        const StaffPlace& st = out.staves[staffIndex];
        const Bar& bar = score.bars[barIndex];
        const bool twoVoices = other != nullptr;
        const float headWidth = width(glyphs::noteheadBlack);
        const float stemThickness = metrics.stemThickness * sp;
        const auto upAnchor = metrics.anchor("noteheadBlack", "stemUpSE");
        const auto downAnchor = metrics.anchor("noteheadBlack", "stemDownNW");
        auto xOf = [&](const Event& e) { return float(view.timeX(double(bar.start + e.start) / ticksPerQuarter)) + 0.25f * sp; };

        auto extremeUp = [&](const std::vector<const Event*>& events) {
            if (twoVoices)
                return v.index == 0;
            int low = 1000, high = -1000;
            for (auto* e : events)
                for (const auto& h : e->heads)
                {
                    low = std::min(low, staffPosition(h.pitch, st.clef, e->ottava));
                    high = std::max(high, staffPosition(h.pitch, st.clef, e->ottava));
                }
            return high - 4 <= 4 - low;
        };
        std::map<int, bool> groupUp;
        {
            std::map<int, std::vector<const Event*>> groups;
            for (const auto& e : v.events)
                if (e.beamGroup >= 0)
                    groups[e.beamGroup].push_back(&e);
            for (auto& [g, events] : groups)
                groupUp[g] = extremeUp(events);
        }

        std::vector<Stem> stems;
        std::vector<float> eventX(v.events.size());
        for (size_t k = 0; k < v.events.size(); ++k)
        {
            const Event& e = v.events[k];
            const int sources = int(out.sources.size());
            out.sources.emplace_back();
            for (const auto& h : e.heads)
                out.sources.back().push_back(h.sourceId);
            float x = xOf(e);
            eventX[k] = x;
            if (e.rest)
            {
                int offset = twoVoices ? (v.index == 0 ? 4 : -4) : 0;
                if (twoVoices) // Clear of the other voice's notes sounding at the same time.
                    for (const auto& o : other->events)
                        if (! o.rest && o.start < e.start + e.duration && o.start + o.duration > e.start)
                            for (const auto& h : o.heads)
                            {
                                const int p = staffPosition(h.pitch, st.clef, o.ottava);
                                if (v.index == 0)
                                    offset = std::max(offset, (p + 5 - 4 + 1) / 2 * 2);
                                else
                                    offset = std::min(offset, -((4 - p + 5 + 1) / 2 * 2));
                            }
                const char32_t g = restGlyph(e.value);
                if (e.wholeBarRest)
                    x = float((view.timeX(double(bar.start) / ticksPerQuarter)
                               + view.timeX(double(bar.start + bar.length) / ticksPerQuarter)) / 2.0) - width(g) / 2;
                glyph(g, x, y(st, (e.value == 1 ? 6 : 4) + offset));
                for (int d = 0; d < e.dots; ++d)
                    glyph(glyphs::augmentationDot, x + width(g) + (0.3f + 0.5f * float(d)) * sp, y(st, 5 + offset));
                continue;
            }
            const bool up = e.beamGroup >= 0 ? groupUp[e.beamGroup] : extremeUp({ &e });
            const char32_t head = e.value <= 1 ? glyphs::noteheadWhole : e.value == 2 ? glyphs::noteheadHalf : glyphs::noteheadBlack;
            const float w = width(head);

            // Seconds in a chord: the second head goes to the other side of the stem.
            std::vector<int> positions;
            for (const auto& h : e.heads)
                positions.push_back(staffPosition(h.pitch, st.clef, e.ottava));
            std::vector<bool> displaced(positions.size(), false);
            if (up)
                for (size_t i = 1; i < positions.size(); ++i)
                    displaced[i] = positions[i] - positions[i - 1] == 1 && ! displaced[i - 1];
            else
                for (size_t i = positions.size() - 1; i-- > 0;)
                    displaced[i] = positions[i + 1] - positions[i] == 1 && ! displaced[i + 1];
            float rightmost = x + w;
            for (size_t i = 0; i < e.heads.size(); ++i)
            {
                const float hx = displaced[i] ? (up ? x + w - stemThickness : x - w + stemThickness) : x;
                const float hy = y(st, positions[i]);
                rightmost = std::max(rightmost, hx + w);
                glyph(head, hx, hy, sources);
                out.heads.push_back({ hx, hy - sp * 0.5f, w, sp, e.heads[i].sourceId });
                const float extension = metrics.legerLineExtension * sp;
                for (int p = -2; p >= positions[i]; p -= 2)
                    line(Role::ledger, hx - extension, y(st, p), hx + w + extension, y(st, p), metrics.legerLineThickness * sp);
                for (int p = 10; p <= positions[i]; p += 2)
                    line(Role::ledger, hx - extension, y(st, p), hx + w + extension, y(st, p), metrics.legerLineThickness * sp);
                ties[{ int(staffIndex), e.heads[i].sourceId }].push_back(
                    { hx, hx + w, hy, up, e.heads[i].tieToNext });
            }
            // Accidentals, from the top, a column further left when the one above is too close.
            std::vector<int> columns;
            const float leftmost = std::any_of(displaced.begin(), displaced.end(), [](bool d) { return d; }) && ! up ? x - w : x;
            for (size_t i = e.heads.size(); i-- > 0;)
            {
                if (! e.heads[i].showAccidental)
                    continue;
                size_t column = 0;
                while (column < columns.size() && std::abs(columns[column] - positions[i]) < 6)
                    ++column;
                if (column == columns.size())
                    columns.push_back(positions[i]);
                else
                    columns[column] = positions[i];
                const char32_t g = accidentalGlyph(e.heads[i].pitch.alter);
                glyph(g, leftmost - 0.2f * sp - width(g) - float(column) * 1.2f * sp, y(st, positions[i]), sources);
            }
            for (size_t i = 0; i < e.heads.size(); ++i)
                for (int d = 0; d < e.dots; ++d)
                {
                    const int p = positions[i] % 2 == 0 ? positions[i] + (up || ! twoVoices ? 1 : -1) : positions[i];
                    glyph(glyphs::augmentationDot, rightmost + (0.3f + 0.5f * float(d)) * sp, y(st, p), sources);
                }

            if (e.value < 2)
                continue;
            Stem s;
            s.event = k;
            s.up = up;
            s.beams = beamsOf(e.value);
            s.sources = sources;
            if (up)
            {
                s.x = x + upAnchor.first * sp - stemThickness / 2;
                s.base = y(st, positions.front()) - upAnchor.second * sp;
                s.tip = std::min(y(st, positions.back()) - 3.5f * sp, y(st, 4));
            }
            else
            {
                s.x = x + downAnchor.first * sp + stemThickness / 2;
                s.base = y(st, positions.back()) - downAnchor.second * sp;
                s.tip = std::max(y(st, positions.front()) + 3.5f * sp, y(st, 4));
            }
            stems.push_back(s);
        }
        for (size_t k = 0; k < v.events.size(); ++k)
        {
            const Event& e = v.events[k];
            if (e.ottava == 0)
                continue;
            float extreme = e.ottava > 0 ? st.top - 1.5f * sp : st.bottom + 2.5f * sp;
            for (const auto& h : e.heads)
            {
                const float hy = y(st, staffPosition(h.pitch, st.clef, e.ottava));
                extreme = e.ottava > 0 ? std::min(extreme, hy - 1.5f * sp) : std::max(extreme, hy + 2.5f * sp);
            }
            for (const auto& s : stems)
                if (s.event == k)
                    extreme = e.ottava > 0 ? std::min(extreme, s.tip - 1.0f * sp) : std::max(extreme, s.tip + 2.0f * sp);
            const float x2 = float(view.timeX(double(bar.start + e.start + e.duration) / ticksPerQuarter));
            ottavas[{ int(staffIndex), v.index }].push_back({ e.ottava, eventX[k], x2, extreme });
        }

        // Beams: a straight line over the group's stems, at most one space of slope, never shorter than 3 spaces.
        std::map<int, std::vector<size_t>> groups;
        for (size_t i = 0; i < stems.size(); ++i)
            if (v.events[stems[i].event].beamGroup >= 0)
                groups[v.events[stems[i].event].beamGroup].push_back(i);
        for (auto& [g, members] : groups)
        {
            auto& first = stems[members.front()];
            auto& last = stems[members.back()];
            const bool up = first.up;
            const float span = std::max(1.0f, last.x - first.x);
            float rise = std::clamp(last.tip - first.tip, -sp, sp);
            auto lineAt = [&](float x, float offset) { return first.tip + offset + rise * (x - first.x) / span; };
            float offset = 0;
            for (size_t m : members)
            {
                const auto& s = stems[m];
                const float minimum = up ? s.base - 3.0f * sp : s.base + 3.0f * sp;
                const float at = lineAt(s.x, 0);
                offset = up ? std::min(offset, std::min(s.tip, minimum) - at) : std::max(offset, std::max(s.tip, minimum) - at);
            }
            for (size_t m : members)
                stems[m].tip = lineAt(stems[m].x, offset);
            const float thickness = metrics.beamThickness * sp;
            const float step = (metrics.beamThickness + metrics.beamSpacing) * sp * (up ? 1.0f : -1.0f);
            const float edge = up ? 0.0f : -thickness;
            int maxBeams = 0;
            for (size_t m : members)
                maxBeams = std::max(maxBeams, stems[m].beams);
            for (int level = 0; level < maxBeams; ++level)
                for (size_t i = 0; i < members.size();)
                {
                    if (stems[members[i]].beams <= level)
                    {
                        ++i;
                        continue;
                    }
                    size_t j = i;
                    while (j + 1 < members.size() && stems[members[j + 1]].beams > level)
                        ++j;
                    float x1 = stems[members[i]].x - stemThickness / 2, x2 = stems[members[j]].x + stemThickness / 2;
                    if (i == j) // A beamlet, toward the neighbour.
                    {
                        const float stub = 1.1f * sp;
                        if (i + 1 < members.size())
                            x2 = x1 + stub;
                        else
                            x1 = x2 - stub;
                    }
                    Item b;
                    b.kind = Item::Kind::beam;
                    b.x = x1;
                    b.x2 = x2;
                    b.y = lineAt(x1, offset) + edge + step * float(level);
                    b.y2 = lineAt(x2, offset) + edge + step * float(level);
                    b.thickness = thickness;
                    out.items.push_back(b);
                    i = j + 1;
                }
        }
        for (const auto& s : stems)
        {
            line(Role::ink, s.x, s.base, s.x, s.tip, stemThickness, s.sources);
            const Event& e = v.events[s.event];
            if (e.beamGroup < 0 && s.beams > 0)
            {
                const char32_t flag = (s.up ? glyphs::flag8thUp : glyphs::flag8thDown) + char32_t(2 * (s.beams - 1));
                glyph(flag, s.x - stemThickness / 2, s.tip, s.sources);
            }
        }

        // Tuplets: the number over (or under) each tuplet beat, with a bracket unless one beam holds the group.
        for (size_t k = 0; k < v.events.size();)
        {
            const Event& e = v.events[k];
            if (e.tupletActual == 0)
            {
                ++k;
                continue;
            }
            size_t j = k;
            while (j + 1 < v.events.size() && v.events[j + 1].tupletGroup == e.tupletGroup && v.events[j + 1].tupletActual == e.tupletActual)
                ++j;
            bool up = true, beamed = e.beamGroup >= 0;
            float extreme = up ? st.top - sp : st.bottom + sp;
            for (size_t m = k; m <= j; ++m)
            {
                beamed = beamed && v.events[m].beamGroup == e.beamGroup;
                for (const auto& s : stems)
                    if (s.event == m)
                        up = s.up;
            }
            extreme = up ? st.top - 0.8f * sp : st.bottom + 2.2f * sp;
            for (const auto& s : stems)
                if (s.event >= k && s.event <= j)
                    extreme = up ? std::min(extreme, s.tip - 0.6f * sp) : std::max(extreme, s.tip + 1.8f * sp);
            const float x1 = eventX[k], x2 = eventX[j] + headWidth;
            std::vector<char32_t> digits;
            for (char c : std::to_string(e.tupletActual))
                digits.push_back(glyphs::tuplet0 + char32_t(c - '0'));
            float numberWidth = 0;
            for (auto d : digits)
                numberWidth += width(d);
            const float nx = (x1 + x2) / 2 - numberWidth / 2;
            float dx = nx;
            for (auto d : digits)
            {
                glyph(d, dx, extreme);
                dx += width(d);
            }
            if (! beamed)
            {
                const float by = extreme - 0.6f * sp, hook = (up ? 0.5f : -0.5f) * sp, t = metrics.tupletBracketThickness * sp;
                line(Role::ink, x1, by, nx - 0.2f * sp, by, t);
                line(Role::ink, nx + numberWidth + 0.2f * sp, by, x2, by, t);
                line(Role::ink, x1, by, x1, by + hook, t);
                line(Role::ink, x2, by, x2, by + hook, t);
            }
            k = j + 1;
        }
    }
};
} // namespace

std::optional<Metrics> Metrics::load(const juce::File& file)
{
    return parse(file.loadFileAsString());
}

std::optional<Metrics> Metrics::parse(const juce::String& text)
{
    const auto json = juce::JSON::parse(text);
    if (! json.isObject())
        return std::nullopt;
    Metrics m;
    const auto defaults = json.getProperty("engravingDefaults", {});
    auto read = [&](const char* key, float& into) {
        if (defaults.hasProperty(key))
            into = float(double(defaults.getProperty(key, into)));
    };
    read("staffLineThickness", m.staffLineThickness);
    read("stemThickness", m.stemThickness);
    read("beamThickness", m.beamThickness);
    read("beamSpacing", m.beamSpacing);
    read("legerLineThickness", m.legerLineThickness);
    read("legerLineExtension", m.legerLineExtension);
    read("thinBarlineThickness", m.thinBarlineThickness);
    read("tieMidpointThickness", m.tieMidpointThickness);
    read("tupletBracketThickness", m.tupletBracketThickness);
    if (auto* boxes = json.getProperty("glyphBBoxes", {}).getDynamicObject())
        for (const auto& p : boxes->getProperties())
        {
            const auto ne = p.value.getProperty("bBoxNE", {}), sw = p.value.getProperty("bBoxSW", {});
            if (ne.size() == 2 && sw.size() == 2)
                m.boxes[p.name.toString().toStdString()] = { float(double(sw[0])), float(double(sw[1])),
                                                             float(double(ne[0])), float(double(ne[1])) };
        }
    if (auto* anchors = json.getProperty("glyphsWithAnchors", {}).getDynamicObject())
        for (const auto& g : anchors->getProperties())
            if (auto* names = g.value.getDynamicObject())
                for (const auto& a : names->getProperties())
                    if (a.value.size() == 2)
                        m.anchors[g.name.toString().toStdString() + "/" + a.name.toString().toStdString()]
                            = { float(double(a.value[0])), float(double(a.value[1])) };
    if (auto* advances = json.getProperty("glyphAdvanceWidths", {}).getDynamicObject())
        for (const auto& p : advances->getProperties())
            m.advances[p.name.toString().toStdString()] = float(double(p.value));
    if (m.boxes.count("noteheadBlack") == 0 || m.anchors.count("noteheadBlack/stemUpSE") == 0)
        return std::nullopt;
    return m;
}

GlyphBox Metrics::box(const std::string& glyph) const
{
    auto it = boxes.find(glyph);
    return it != boxes.end() ? it->second : GlyphBox { 0, -0.5f, 1.0f, 0.5f };
}

std::pair<float, float> Metrics::anchor(const std::string& glyph, const std::string& name) const
{
    auto it = anchors.find(glyph + "/" + name);
    return it != anchors.end() ? it->second : std::pair<float, float> { 0.0f, 0.0f };
}

Layout layoutScore(const Score& score, const Metrics& metrics, const View& view)
{
    Layout out;
    Builder b { score, metrics, view, out, view.staffSpace, {}, {} };
    const float sp = view.staffSpace;
    out.staves = placeStaves(score, view, out.height);
    if (score.bars.empty())
        return out;

    const auto& lastBar = score.bars.back();
    const float barOffset = 0.75f * sp;
    const float left = float(std::max(view.visibleLeft, view.timeX(0.0) - barOffset));
    const float right = float(std::min(view.visibleRight, view.timeX(double(lastBar.start + lastBar.length) / ticksPerQuarter) - barOffset));
    for (const auto& st : out.staves)
        staffLines(st, sp, [&](float y) { b.line(Role::staffLine, left, y, right, y, metrics.staffLineThickness * sp); });

    const bool grand = out.staves.size() > 1;
    for (size_t i = 0; i <= score.bars.size(); ++i)
    {
        const int tick = i < score.bars.size() ? score.bars[i].start : lastBar.start + lastBar.length;
        const float x = float(view.timeX(double(tick) / ticksPerQuarter)) - barOffset;
        if (x < view.visibleLeft - 4 * sp || x > view.visibleRight + 4 * sp)
            continue;
        if (grand)
            b.line(Role::barLine, x, out.staves.front().top, x, out.staves.back().bottom, metrics.thinBarlineThickness * sp);
        else
            for (const auto& st : out.staves)
                b.line(Role::barLine, x, st.clef == Clef::rhythm ? st.top + sp : st.top, x,
                       st.clef == Clef::rhythm ? st.bottom - sp : st.bottom, metrics.thinBarlineThickness * sp);
        if (i > 0 && i < score.bars.size() && score.bars[i].meterChange)
            for (const auto& st : out.staves)
                b.timeSignature(score.bars[i].numerator, score.bars[i].denominator, x - 0.5f * sp, st);
    }

    for (size_t bar = 0; bar < score.bars.size(); ++bar)
    {
        const auto& info = score.bars[bar];
        const double x0 = view.timeX(double(info.start) / ticksPerQuarter);
        const double x1 = view.timeX(double(info.start + info.length) / ticksPerQuarter);
        if (x1 < view.visibleLeft - 8 * sp || x0 > view.visibleRight + 8 * sp)
            continue;
        for (size_t staff = 0; staff < score.staves.size(); ++staff)
        {
            const auto& voices = score.staves[staff].bars[bar].voices;
            for (size_t k = 0; k < voices.size(); ++k)
                b.voice(staff, bar, voices[k], voices.size() > 1 ? &voices[1 - k] : nullptr);
        }
    }

    // Ties, between consecutive heads of the same note.
    for (const auto& [key, ends] : b.ties)
        for (size_t i = 0; i + 1 < ends.size(); ++i)
        {
            if (! ends[i].toNext)
                continue;
            const float bow = (ends[i].stemUp ? 1.0f : -1.0f);
            Item t;
            t.kind = Item::Kind::tie;
            t.x = ends[i].right + 0.1f * sp;
            t.x2 = ends[i + 1].x - 0.1f * sp;
            t.y = ends[i].y + bow * 0.6f * sp;
            t.y2 = ends[i + 1].y + bow * 0.6f * sp;
            t.thickness = bow * std::clamp((t.x2 - t.x) * 0.12f, 0.4f * sp, 1.0f * sp);
            out.items.push_back(t);
        }

    // Ottava lines: the sign at the first event of a run, a dashed line to its last, a hook at the end.
    for (const auto& [key, spans] : b.ottavas)
        for (size_t i = 0; i < spans.size();)
        {
            size_t j = i;
            float extreme = spans[i].extreme;
            while (j + 1 < spans.size() && spans[j + 1].shift == spans[i].shift && spans[j + 1].x1 - spans[j].x2 < 0.5f * sp)
            {
                ++j;
                extreme = spans[i].shift > 0 ? std::min(extreme, spans[j].extreme) : std::max(extreme, spans[j].extreme);
            }
            const int shift = spans[i].shift;
            const char32_t sign = shift > 1 ? glyphs::quindicesimaAlta : shift > 0 ? glyphs::ottavaAlta : glyphs::ottavaBassaVb;
            b.glyph(sign, spans[i].x1, extreme);
            const float t = metrics.tupletBracketThickness * sp, ly = extreme - (shift > 0 ? 0.9f * sp : -0.1f * sp);
            const float end = spans[j].x2 - 0.75f * sp;
            for (float x = spans[i].x1 + b.width(sign) + 0.4f * sp; x < end; x += 1.0f * sp)
                b.line(Role::ink, x, ly, std::min(end, x + 0.5f * sp), ly, t);
            b.line(Role::ink, end, ly, end, ly + (shift > 0 ? 0.8f * sp : -0.8f * sp), t);
            i = j + 1;
        }
    return out;
}

float layoutHeader(const Score& score, const Metrics& metrics, const View& view, double quarter, std::vector<Item>& out)
{
    Layout scratch;
    Builder b { score, metrics, view, scratch, view.staffSpace, {}, {} };
    const float sp = view.staffSpace;
    scratch.staves = placeStaves(score, view, scratch.height);
    const Bar* bar = score.bars.empty() ? nullptr : &score.bars.front();
    for (const auto& candidate : score.bars)
        if (double(candidate.start) / ticksPerQuarter <= quarter)
            bar = &candidate;
    // Key signature positions per clef, in the order of the line of fifths.
    auto keyPositions = [](Clef clef, bool sharp) -> std::array<int, 7> {
        switch (clef)
        {
            case Clef::bass: return sharp ? std::array<int, 7> { 6, 3, 7, 4, 1, 5, 2 } : std::array<int, 7> { 2, 5, 1, 4, 0, 3, -1 };
            case Clef::alto: return sharp ? std::array<int, 7> { 7, 4, 8, 5, 2, 6, 3 } : std::array<int, 7> { 3, 6, 2, 5, 1, 4, 0 };
            case Clef::tenor: return sharp ? std::array<int, 7> { 2, 6, 3, 7, 4, 8, 5 } : std::array<int, 7> { 5, 8, 4, 7, 3, 6, 2 };
            default: return sharp ? std::array<int, 7> { 8, 5, 9, 6, 3, 7, 4 } : std::array<int, 7> { 4, 7, 3, 6, 2, 5, 1 };
        }
    };
    float width = 0;
    for (const auto& st : scratch.staves)
    {
        float x = 0.5f * sp;
        const char32_t clef = st.clef == Clef::treble ? glyphs::gClef
                            : st.clef == Clef::bass ? glyphs::fClef
                            : st.clef == Clef::rhythm ? glyphs::percussionClef
                                                      : glyphs::cClef;
        const int clefPosition = st.clef == Clef::treble ? 2 : st.clef == Clef::bass || st.clef == Clef::tenor ? 6 : 4;
        b.glyph(clef, x, b.y(st, clefPosition));
        x += b.width(clef) + 0.6f * sp;
        const int fifths = st.clef == Clef::rhythm ? 0 : score.key.fifths;
        const char32_t g = fifths > 0 ? glyphs::accidentalSharp : glyphs::accidentalFlat;
        const auto positions = keyPositions(st.clef, fifths > 0);
        for (int i = 0; i < std::min(7, std::abs(fifths)); ++i)
        {
            b.glyph(g, x, b.y(st, positions[size_t(i)]));
            x += b.width(g) + 0.1f * sp;
        }
        x += 0.5f * sp;
        if (bar != nullptr)
        {
            const float digitWidth = 2.0f * sp * float(std::max(std::to_string(bar->numerator).size(), std::to_string(bar->denominator).size()));
            b.timeSignature(bar->numerator, bar->denominator, x + digitWidth, st);
            x += digitWidth;
        }
        width = std::max(width, x + 0.8f * sp);
    }
    for (const auto& st : scratch.staves)
        staffLines(st, sp, [&](float y) { b.line(Role::staffLine, 0, y, width, y, metrics.staffLineThickness * sp); });
    b.line(Role::barLine, 0.2f * sp, scratch.staves.front().top, 0.2f * sp, scratch.staves.back().bottom, metrics.thinBarlineThickness * sp);
    out = std::move(scratch.items);
    return width;
}
}
