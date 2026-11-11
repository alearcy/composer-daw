#include <juce_events/juce_events.h>
#include "AudioInputPermission.h"
#import <AVFoundation/AVFoundation.h>

namespace composer
{
bool audioInputPermissionGranted()
{
    return [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio] == AVAuthorizationStatusAuthorized;
}
void requestAudioInputPermission(std::function<void(bool)> callback)
{
    [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL granted)
    {
        juce::MessageManager::callAsync([callback, granted] { callback(granted); });
    }];
}
}
