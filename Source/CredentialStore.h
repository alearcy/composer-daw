#pragma once
#include <juce_core/juce_core.h>

// D89: API keys in the system credential store (macOS Keychain), one per provider; never in the project or in
// settings files. Windows Credential Manager and libsecret arrive with those platforms.
namespace composer::credentials
{
juce::Result store(const juce::String& provider, const juce::String& key);
juce::String load(const juce::String& provider); // empty when there is none
juce::Result remove(const juce::String& provider);
}
