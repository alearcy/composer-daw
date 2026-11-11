#pragma once
#include <functional>
namespace composer
{
#if JUCE_MAC
bool audioInputPermissionGranted();
void requestAudioInputPermission(std::function<void(bool)>);
#else
inline bool audioInputPermissionGranted() { return true; }
inline void requestAudioInputPermission(std::function<void(bool)> callback) { callback(true); }
#endif
}
