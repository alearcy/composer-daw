#include <juce_events/juce_events.h>
#include "AudioInputPermission.h"
#import <AVFoundation/AVFoundation.h>
#include <atomic>

namespace composer
{
namespace
{
// Asking AVFoundation costs about a millisecond and the track controls ask on every scroll and transport tick, per
// track: the answer is kept for a second (a change in System Settings shows within it) and refreshed at once when
// the request completes.
std::atomic<double> checkedAt { -1.0e9 };
std::atomic<bool> granted { false };
}
bool audioInputPermissionGranted()
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    if (now - checkedAt.load() < 1000.0) return granted.load();
    const auto ask = [] { return [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio] == AVAuthorizationStatusAuthorized; };
    const bool first = checkedAt.exchange(now) < 0;
    // The first answer is waited for; later ones are asked off the message thread (the call can take several
    // milliseconds there) and the answer kept meanwhile is returned.
    if (first) granted.store(ask());
    else dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{ granted.store(ask()); });
    return granted.load();
}
void requestAudioInputPermission(std::function<void(bool)> callback)
{
    [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL isGranted)
    {
        granted.store(isGranted);
        checkedAt.store(juce::Time::getMillisecondCounterHiRes());
        juce::MessageManager::callAsync([callback, isGranted] { callback(isGranted); });
    }];
}
}
