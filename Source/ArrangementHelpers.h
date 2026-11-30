#pragma once
// Private to the files split from Arrangement.cpp: helpers more than one of them uses.
#include "ArrangementTimeline.h"

namespace te = tracktion;

namespace composer
{
struct Arrangement::ColourDialogWindow : juce::DialogWindow
{
    // Any close gesture (X, Escape) cancels the preview without touching the model.
    ColourDialogWindow(Arrangement& a, juce::String title, juce::Colour background)
        : DialogWindow(title, background, true, true), owner(a) {}
    void closeButtonPressed() override { owner.cancelColour(); }
    Arrangement& owner;
};
}
