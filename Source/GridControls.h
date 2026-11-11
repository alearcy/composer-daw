#pragma once
#include "Grid.h"
#include <juce_gui_basics/juce_gui_basics.h>

// D39 grid selector (snap value and feel), shared by the MIDI editor's and the arrangement's tool rows:
// both show and change the one project grid.
namespace composer::gridControls
{
// Ids: 1 Free, 2 Auto, then grid::values from Bar to 1/64.
inline void setup(juce::ComboBox& snap, juce::ComboBox& feel, std::function<void(std::function<void(grid::Setting&)>)> change)
{
    snap.setTitle("Griglia di snap");
    snap.addItem("Libero", 1);
    snap.addItem("Auto", 2);
    for (int i = 0; i < static_cast<int>(std::size(grid::values)); ++i)
        snap.addItem(grid::name(grid::values[i], grid::Feel::straight), i + 3);
    snap.onChange = [&snap, change]
    {
        const auto id = snap.getSelectedId();
        change([id](grid::Setting& s)
        {
            s.mode = id == 1 ? grid::Mode::free : id == 2 ? grid::Mode::automatic : grid::Mode::fixed;
            if (id >= 3) s.value = grid::values[id - 3];
        });
    };
    feel.setTitle("Suddivisione della griglia");
    feel.addItemList({ "Normale", "Terzina", "Puntata" }, 1);
    feel.onChange = [&feel, change]
    {
        const auto value = static_cast<grid::Feel>(feel.getSelectedItemIndex());
        change([value](grid::Setting& s) { s.feel = value; });
    };
}

// The setting, with Auto naming the value in force at this surface's zoom.
inline void sync(juce::ComboBox& snap, juce::ComboBox& feel, const grid::Setting& setting, int autoValue)
{
    if (snap.getNumItems() == 0 || feel.getNumItems() == 0) return; // not set up yet
    const auto* found = std::find(std::begin(grid::values), std::end(grid::values), setting.value);
    const int id = setting.mode == grid::Mode::free ? 1 : setting.mode == grid::Mode::automatic ? 2
                 : 3 + static_cast<int>(found - std::begin(grid::values));
    snap.changeItemText(2, juce::String::fromUTF8("Auto \xc2\xb7 ") + grid::name(autoValue, setting.feel));
    snap.setSelectedId(id, juce::dontSendNotification);
    // changeItemText does not refresh the shown text of the selected item.
    if (id == 2) snap.setText(snap.getItemText(1), juce::dontSendNotification);
    feel.setSelectedItemIndex(static_cast<int>(setting.feel), juce::dontSendNotification);
}
}
