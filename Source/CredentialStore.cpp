#include "CredentialStore.h"
#if JUCE_MAC
 #include <Security/Security.h>
#endif

namespace composer::credentials
{
#if JUCE_MAC
namespace
{
struct Query
{
    explicit Query(const juce::String& provider)
        : values(CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks))
    {
        CFDictionarySetValue(values, kSecClass, kSecClassGenericPassword);
        string(kSecAttrService, "com.arcidiaco.clef.ai");
        string(kSecAttrAccount, provider);
    }
    ~Query() { CFRelease(values); }
    void string(const void* key, const juce::String& text)
    {
        auto value = CFStringCreateWithCString(nullptr, text.toRawUTF8(), kCFStringEncodingUTF8);
        CFDictionarySetValue(values, key, value);
        CFRelease(value);
    }
    CFMutableDictionaryRef values;
};
}
juce::Result store(const juce::String& provider, const juce::String& key)
{
    if (const auto removed = remove(provider); removed.failed()) return removed;
    Query query(provider);
    auto data = CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(key.toRawUTF8()), static_cast<CFIndex>(key.getNumBytesAsUTF8()));
    CFDictionarySetValue(query.values, kSecValueData, data);
    const auto status = SecItemAdd(query.values, nullptr);
    CFRelease(data);
    return status == errSecSuccess ? juce::Result::ok() : juce::Result::fail("The Keychain refused the key (" + juce::String(static_cast<int>(status)) + ").");
}
juce::String load(const juce::String& provider)
{
    Query query(provider);
    CFDictionarySetValue(query.values, kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue(query.values, kSecMatchLimit, kSecMatchLimitOne);
    CFTypeRef found = nullptr;
    if (SecItemCopyMatching(query.values, &found) != errSecSuccess || found == nullptr) return {};
    auto data = static_cast<CFDataRef>(found);
    const auto key = juce::String::fromUTF8(reinterpret_cast<const char*>(CFDataGetBytePtr(data)), static_cast<int>(CFDataGetLength(data)));
    CFRelease(found);
    return key;
}
juce::Result remove(const juce::String& provider)
{
    Query query(provider);
    const auto status = SecItemDelete(query.values);
    return status == errSecSuccess || status == errSecItemNotFound
        ? juce::Result::ok() : juce::Result::fail("The Keychain could not remove the key (" + juce::String(static_cast<int>(status)) + ").");
}
#else
juce::Result store(const juce::String&, const juce::String&) { return juce::Result::fail("No credential store on this system yet."); }
juce::String load(const juce::String&) { return {}; }
juce::Result remove(const juce::String&) { return juce::Result::ok(); }
#endif
}
