#include "PluginList.h"

namespace composer
{
namespace
{
const juce::Identifier dragPlugin { "composerPlugin" }, dragInstrument { "instrument" };
constexpr int indent = 10, starWidth = 14;

juce::Image dragChip(const juce::String& name)
{
    const auto font = style::font(12.0f);
    const int w = juce::roundToInt(juce::TextLayout::getStringWidth(font, name)) + 16;
    juce::Image image(juce::Image::ARGB, w, 22, true);
    juce::Graphics g(image);
    g.setColour(palette::field);
    g.fillRoundedRectangle(image.getBounds().toFloat(), 2.0f);
    g.setColour(palette::text);
    g.setFont(font);
    g.drawText(name, 8, 0, w - 16, 22, juce::Justification::centredLeft, false);
    return image;
}

juce::String makerOf(const juce::PluginDescription& plugin)
{
    return plugin.manufacturerName.trim().isNotEmpty() ? plugin.manufacturerName.trim() : juce::String("Unknown maker");
}
}

//==============================================================================
class PluginList::List final : public juce::Component
{
public:
    explicit List(PluginList& owner) : browser(owner)
    {
        setTitle("Installed plugins");
        setWantsKeyboardFocus(true);
    }
    void paint(juce::Graphics& g) override
    {
        const bool searching = browser.search.getText().trim().isNotEmpty();
        for (int i = 0; i < static_cast<int>(browser.list.size()); ++i)
        {
            const auto& row = browser.list[static_cast<size_t>(i)];
            const auto area = browser.rowBounds(i);
            if (!g.getClipBounds().intersects(area)) continue;
            if (row.kind == Row::Kind::heading)
            {
                g.setColour(palette::secondary);
                g.setFont(style::font(11.0f));
                g.drawText(row.name, area.withTrimmedLeft(indent), juce::Justification::bottomLeft, false);
                continue;
            }
            if (i == browser.hovered && i != browser.selected)
            {
                g.setColour(palette::field);
                g.fillRect(area);
            }
            if (i == browser.selected)
            {
                g.setColour(palette::accent.withAlpha(0.8f));
                g.drawRect(area.toFloat().reduced(0.75f), 1.5f);
            }
            auto text = area.withTrimmedLeft(row.kind == Row::Kind::maker || searching ? indent : row.group == "favourites" ? 22 : 30)
                            .withTrimmedRight(indent);
            if (row.kind == Row::Kind::maker)
            {
                g.setColour(palette::secondary);
                g.setFont(style::font(10.0f));
                g.drawText(browser.foldedMakers.count(row.group + "/" + row.name) ? juce::String::fromUTF8("▸") : juce::String::fromUTF8("▾"),
                           text.removeFromLeft(14), juce::Justification::centredLeft, false);
                g.drawText(juce::String(row.count), text.removeFromRight(24), juce::Justification::centredRight, false);
                g.setColour(palette::text);
                g.setFont(style::font(12.0f).boldened());
                g.drawText(row.name, text, juce::Justification::centredLeft, true);
                continue;
            }
            // The star shows on a favourite, and on hover or selection so it can be set.
            const auto star = text.removeFromLeft(starWidth);
            if (row.favourite || i == browser.hovered || i == browser.selected)
            {
                g.setColour(row.favourite ? style::colours::solo : palette::disabled);
                g.setFont(style::font(11.0f));
                g.drawText(row.favourite ? juce::String::fromUTF8("★") : juce::String::fromUTF8("☆"), star, juce::Justification::centredLeft, false);
            }
            const auto caption = searching ? makerOf(row.plugin) + juce::String::fromUTF8(" · ") + formatName(row.plugin) : formatName(row.plugin);
            g.setFont(style::font(10.0f));
            g.setColour(palette::secondary);
            const int captionWidth = juce::roundToInt(juce::TextLayout::getStringWidth(style::font(10.0f), caption)) + 6;
            g.drawText(caption, text.removeFromRight(captionWidth), juce::Justification::centredRight, false);
            g.setColour(palette::text);
            g.setFont(style::font(12.0f));
            g.drawText(row.name, text, juce::Justification::centredLeft, true);
        }
        if (browser.installed == 0)
        {
            g.setColour(palette::secondary);
            g.setFont(style::font(11.0f));
            g.drawFittedText("No VST3 or Audio Unit plugins found yet: Rescan looks for them.",
                             browser.rowBounds(static_cast<int>(browser.list.size())).withHeight(36).reduced(indent, 0), juce::Justification::topLeft, 2);
        }
    }
    void mouseMove(const juce::MouseEvent& event) override { hover(browser.rowAt(event.getPosition())); }
    void mouseExit(const juce::MouseEvent&) override { hover(-1); }
    void mouseDown(const juce::MouseEvent& event) override
    {
        grabKeyboardFocus();
        dragging = false;
        const int index = browser.rowAt(event.getPosition());
        if (index < 0) { browser.selectRow(-1); return; }
        const auto& row = browser.list[static_cast<size_t>(index)];
        if (row.kind == Row::Kind::heading) return;
        browser.selectRow(index);
        if (row.kind == Row::Kind::maker)
        {
            const auto key = row.group + "/" + row.name;
            if (browser.foldedMakers.count(key)) browser.foldedMakers.erase(key);
            else browser.foldedMakers.insert(key);
            browser.rebuildRows();
            return;
        }
        const bool searching = browser.search.getText().trim().isNotEmpty();
        const int starLeft = searching ? indent : row.group == "favourites" ? 22 : 30;
        if (event.x >= starLeft && event.x < starLeft + starWidth) browser.toggleFavourite(index);
    }
    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (dragging || event.getDistanceFromDragStart() < 5) return;
        const int index = browser.rowAt(event.getMouseDownPosition());
        if (index < 0 || browser.list[static_cast<size_t>(index)].kind != Row::Kind::plugin) return;
        const auto& plugin = browser.list[static_cast<size_t>(index)].plugin;
        if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor(this))
        {
            dragging = true;
            container->startDragging(dragDescription(plugin), this, juce::ScaledImage(dragChip(plugin.name)), false);
        }
    }
    void mouseDoubleClick(const juce::MouseEvent& event) override
    {
        const int index = browser.rowAt(event.getPosition());
        if (index >= 0 && browser.list[static_cast<size_t>(index)].kind == Row::Kind::plugin) browser.insertRow(index);
    }
    bool keyPressed(const juce::KeyPress& key) override
    {
        const int count = static_cast<int>(browser.list.size());
        const auto step = [&](int direction)
        {
            for (int i = browser.selected + direction; i >= 0 && i < count; i += direction)
                if (browser.list[static_cast<size_t>(i)].kind != Row::Kind::heading) { browser.selectRow(i); return; }
        };
        if (key == juce::KeyPress::downKey) { step(1); return true; }
        if (key == juce::KeyPress::upKey) { step(-1); return true; }
        if (key == juce::KeyPress::returnKey && browser.selected >= 0) { browser.insertRow(browser.selected); return true; }
        return false;
    }
private:
    void hover(int index)
    {
        if (browser.hovered == index) return;
        browser.hovered = index;
        repaint();
    }
    PluginList& browser;
    bool dragging = false;
};

//==============================================================================
PluginList::PluginList(ProjectSession& owner) : session(owner)
{
    setTitle("Plugins");
    body = std::make_unique<List>(*this);
    scroller.setViewedComponent(body.get(), false);
    scroller.setScrollBarsShown(true, false);
    scroller.setScrollBarThickness(8);
    addAndMakeVisible(scroller);
    search.setTitle("Search plugins by name or maker");
    search.setTextToShowWhenEmpty("Name or maker", palette::secondary);
    search.setIndents(22, 4);
    search.onTextChange = [this] { rebuildRows(); };
    search.onEscapeKey = [this] { search.clear(); rebuildRows(); };
    addAndMakeVisible(search);
    rescanButton.setTitle("Rescan plugins");
    rescanButton.onClick = [this] { if (onRescan) onRescan(); };
    addAndMakeVisible(rescanButton);
    rescan();
}

PluginList::~PluginList() = default;

juce::var PluginList::dragDescription(const juce::PluginDescription& plugin)
{
    auto* object = new juce::DynamicObject();
    if (auto xml = plugin.createXml()) object->setProperty(dragPlugin, xml->toString());
    object->setProperty(dragInstrument, plugin.isInstrument);
    return juce::var(object);
}

std::optional<juce::PluginDescription> PluginList::pluginFor(const juce::var& description)
{
    const auto xml = juce::parseXML(description[dragPlugin].toString());
    juce::PluginDescription plugin;
    if (xml == nullptr || !plugin.loadFromXml(*xml)) return {};
    return plugin;
}

juce::String PluginList::formatName(const juce::PluginDescription& plugin)
{
    return plugin.pluginFormatName == "AudioUnit" ? juce::String("AU") : plugin.pluginFormatName;
}

void PluginList::rescan() { rebuildRows(); }

void PluginList::setSearch(const juce::String& text)
{
    search.setText(text, false);
    rebuildRows();
}

void PluginList::rebuildRows()
{
    const auto previous = juce::isPositiveAndBelow(selected, static_cast<int>(list.size())) ? list[static_cast<size_t>(selected)] : Row {};
    list.clear();
    auto instruments = session.instruments(), effects = session.effects();
    installed = instruments.size() + effects.size();
    const auto favourites = session.favouritePlugins();
    const auto query = search.getText().trim();
    const auto byName = [](const juce::PluginDescription& a, const juce::PluginDescription& b)
    {
        const int maker = makerOf(a).compareIgnoreCase(makerOf(b));
        if (maker != 0) return maker < 0;
        const int name = a.name.compareIgnoreCase(b.name);
        return name != 0 ? name < 0 : a.pluginFormatName < b.pluginFormatName;
    };
    std::vector<juce::PluginDescription> all;
    for (const auto& plugin : instruments) all.push_back(plugin);
    for (const auto& plugin : effects) all.push_back(plugin);
    std::sort(all.begin(), all.end(), byName);
    const auto isFavourite = [&](const juce::PluginDescription& plugin) { return favourites.contains(plugin.createIdentifierString()); };
    if (query.isNotEmpty())
    {
        // Flat, by name, each with its maker and format.
        std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.name.compareIgnoreCase(b.name) < 0; });
        for (const auto& plugin : all)
            if (plugin.name.containsIgnoreCase(query) || makerOf(plugin).containsIgnoreCase(query))
                list.push_back({ Row::Kind::plugin, plugin.name, "search", plugin, isFavourite(plugin) });
    }
    else
    {
        std::vector<juce::PluginDescription> favoured;
        for (const auto& plugin : all) if (isFavourite(plugin)) favoured.push_back(plugin);
        if (!favoured.empty())
        {
            list.push_back({ Row::Kind::heading, "FAVOURITES" });
            std::sort(favoured.begin(), favoured.end(), [](const auto& a, const auto& b) { return a.name.compareIgnoreCase(b.name) < 0; });
            for (const auto& plugin : favoured) list.push_back({ Row::Kind::plugin, plugin.name, "favourites", plugin, true });
        }
        for (const bool instrument : { true, false })
        {
            const juce::String group = instrument ? "instruments" : "effects";
            std::vector<juce::PluginDescription> kind;
            for (const auto& plugin : all) if (plugin.isInstrument == instrument) kind.push_back(plugin);
            if (kind.empty()) continue;
            list.push_back({ Row::Kind::heading, instrument ? "INSTRUMENTS" : "EFFECTS" });
            for (size_t i = 0; i < kind.size();)
            {
                const auto maker = makerOf(kind[i]);
                size_t end = i;
                while (end < kind.size() && makerOf(kind[end]) == maker) ++end;
                list.push_back({ Row::Kind::maker, maker, group, {}, false, static_cast<int>(end - i) });
                if (!foldedMakers.count(group + "/" + maker))
                    for (size_t j = i; j < end; ++j) list.push_back({ Row::Kind::plugin, kind[j].name, group, kind[j], isFavourite(kind[j]) });
                i = end;
            }
        }
    }
    selected = -1;
    for (int i = 0; i < static_cast<int>(list.size()); ++i)
    {
        const auto& row = list[static_cast<size_t>(i)];
        if (row.kind == previous.kind && row.name == previous.name && row.group == previous.group
            && row.plugin.createIdentifierString() == previous.plugin.createIdentifierString()) selected = i;
    }
    resized();
    if (body) body->repaint();
    repaint();
}

juce::Rectangle<int> PluginList::rowBounds(int index) const
{
    int y = 0;
    for (int i = 0; i < index && i < static_cast<int>(list.size()); ++i) y += list[static_cast<size_t>(i)].kind == Row::Kind::heading ? rowHeight + 6 : rowHeight;
    const int h = index < static_cast<int>(list.size()) && list[static_cast<size_t>(index)].kind == Row::Kind::heading ? rowHeight + 6 : rowHeight;
    return { 0, y, body ? body->getWidth() : getWidth(), h };
}

int PluginList::rowAt(juce::Point<int> point) const
{
    for (int i = 0; i < static_cast<int>(list.size()); ++i)
        if (rowBounds(i).contains(point)) return i;
    return -1;
}

void PluginList::selectRow(int index)
{
    selected = juce::isPositiveAndBelow(index, static_cast<int>(list.size())) ? index : -1;
    if (selected >= 0) scroller.setViewPosition(0, std::clamp(scroller.getViewPositionY(), rowBounds(selected).getBottom() - scroller.getHeight(), rowBounds(selected).getY()));
    if (body) body->repaint();
}

void PluginList::insertRow(int index)
{
    if (!juce::isPositiveAndBelow(index, static_cast<int>(list.size()))) return;
    const auto& row = list[static_cast<size_t>(index)];
    if (row.kind == Row::Kind::plugin && onInsert) onInsert(row.plugin);
}

void PluginList::toggleFavourite(int index)
{
    if (!juce::isPositiveAndBelow(index, static_cast<int>(list.size()))) return;
    const auto row = list[static_cast<size_t>(index)];
    if (row.kind != Row::Kind::plugin) return;
    session.setFavouritePlugin(row.plugin, !row.favourite);
    rebuildRows();
}

void PluginList::paint(juce::Graphics& g)
{
    g.setColour(palette::secondary);
    g.setFont(style::font(10.0f));
    g.drawText(juce::String(installed) + (installed == 1 ? " plugin" : " plugins"),
               10, getHeight() - footerHeight, getWidth() - 20, footerHeight - 4, juce::Justification::centredLeft, true);
}

void PluginList::paintOverChildren(juce::Graphics& g)
{
    const auto glass = juce::Rectangle<float>(12.0f, 12.0f).withPosition(search.getX() + 7.0f, search.getY() + (searchHeight - 12) * 0.5f);
    g.setColour(palette::secondary);
    g.drawEllipse(glass.withSize(8.0f, 8.0f), 1.3f);
    g.drawLine(glass.getX() + 7.0f, glass.getY() + 7.0f, glass.getRight(), glass.getBottom(), 1.3f);
}

void PluginList::resized()
{
    rescanButton.setBounds(getWidth() - 8 - 60, 0, 60, searchHeight);
    search.setBounds(8, 0, std::max(0, rescanButton.getX() - 6 - 8), searchHeight);
    const int top = searchHeight + 8;
    scroller.setBounds(0, top, getWidth(), std::max(0, getHeight() - top - footerHeight));
    int total = 0;
    for (const auto& row : list) total += row.kind == Row::Kind::heading ? rowHeight + 6 : rowHeight;
    if (body) body->setSize(scroller.getMaximumVisibleWidth(), std::max(total + 40, scroller.getHeight()));
}

// A scan finished elsewhere shows when the pointer comes back, or the segment opens again.
void PluginList::mouseEnter(const juce::MouseEvent&) { rescan(); }
void PluginList::visibilityChanged() { if (isShowing()) rescan(); }
}
