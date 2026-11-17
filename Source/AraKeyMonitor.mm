#include "AraKeyMonitor.h"
#import <AppKit/AppKit.h>

namespace composer
{
namespace
{
juce::KeyPress keyOf(NSEvent* event)
{
    NSString* characters = [event charactersIgnoringModifiers];
    if (characters == nil || [characters length] == 0) return {};
    const unichar c = [characters characterAtIndex: 0];
    int code = 0;
    switch (c)
    {
        case ' ':                   code = juce::KeyPress::spaceKey; break;
        case '\r': case 3:          code = juce::KeyPress::returnKey; break;
        case NSHomeFunctionKey:     code = juce::KeyPress::homeKey; break;
        case NSEndFunctionKey:      code = juce::KeyPress::endKey; break;
        default:                    code = c < 128 ? static_cast<int>(juce::CharacterFunctions::toUpperCase(static_cast<juce::juce_wchar>(c))) : 0; break;
    }
    if (code == 0) return {};
    const auto flags = [event modifierFlags];
    int modifiers = 0;
    if (flags & NSEventModifierFlagShift)   modifiers |= juce::ModifierKeys::shiftModifier;
    if (flags & NSEventModifierFlagControl) modifiers |= juce::ModifierKeys::ctrlModifier;
    if (flags & NSEventModifierFlagOption)  modifiers |= juce::ModifierKeys::altModifier;
    if (flags & NSEventModifierFlagCommand) modifiers |= juce::ModifierKeys::commandModifier;
    return juce::KeyPress(code, juce::ModifierKeys(modifiers), static_cast<juce::juce_wchar>(c));
}
}

AraKeyMonitor::AraKeyMonitor(juce::Component& host, std::function<bool(const juce::KeyPress&)> handler)
{
    juce::Component::SafePointer<juce::Component> safe(&host);
    id monitor = [NSEvent addLocalMonitorForEventsMatchingMask: NSEventMaskKeyDown
                                                       handler: ^NSEvent* (NSEvent* event)
    {
        auto* peer = safe != nullptr ? safe->getPeer() : nullptr;
        if (peer == nullptr) return event;
        NSView* view = (NSView*) peer->getNativeHandle();
        id responder = [[event window] firstResponder];
        if (view == nil || [event window] != [view window] || responder == view
            || ! [responder isKindOfClass: [NSView class]] || [responder isKindOfClass: [NSText class]]
            || ! [(NSView*) responder isDescendantOf: view])
            return event;
        const auto key = keyOf(event);
        return key.isValid() && handler(key) ? nil : event;
    }];
    token = (void*) CFBridgingRetain(monitor);
}

AraKeyMonitor::~AraKeyMonitor()
{
    if (token == nullptr) return;
    id monitor = CFBridgingRelease(token);
    [NSEvent removeMonitor: monitor];
}
}
