#include "ComposerStyleMotion.h"
#include <algorithm>
#include <map>

namespace composer::style::motion
{
namespace
{
bool& switchedOn() { static bool on = true; return on; }
const std::function<float(float)>& outCurve() { static const auto f = juce::Easings::createCubicBezier(0.2f, 0.0f, 0.0f, 1.0f); return f; }
const std::function<float(float)>& inCurve() { static const auto f = juce::Easings::createCubicBezier(0.4f, 0.0f, 1.0f, 1.0f); return f; }
}

#if ! JUCE_MAC
bool reduceMotion() { return false; }
#endif

float easeOut(float p) { return outCurve()(juce::jlimit(0.0f, 1.0f, p)); }
float easeIn(float p) { return inCurve()(juce::jlimit(0.0f, 1.0f, p)); }
void setEnabled(bool on) { switchedOn() = on; }
bool enabled() { return switchedOn(); }
int duration(int ms, Kind kind)
{
    if (!enabled()) return 0;
    if (kind == Kind::move && reduceMotion()) return 0;
    return ms;
}

Tween::Tween(juce::Component& h, std::function<void()> onFrame, float initial)
    : host(h), frame(std::move(onFrame)), current(initial), goal(initial), updater(&h) {}
Tween::~Tween() { stop(); }
void Tween::stop()
{
    if (animator) { updater.removeAnimator(*animator); animator.reset(); }
}
void Tween::jump(float v)
{
    stop();
    const bool changed = current != v;
    current = goal = v;
    if (changed && frame) frame();
}
void Tween::set(float target, int ms, Curve curve, Kind kind)
{
    if (target == goal) return;
    const int length = duration(ms, kind);
    if (length <= 0 || host.getPeer() == nullptr) { jump(target); return; }
    stop();
    from = current;
    goal = target;
    animator = juce::ValueAnimatorBuilder {}
        .withDurationMs(length)
        .withEasing(curve == Curve::out ? outCurve() : inCurve())
        .withValueChangedCallback([this](float p)
        {
            current = p >= 1.0f ? goal : from + (goal - from) * p;
            if (frame) frame();
        })
        .build();
    updater.addAnimator(*animator, [this] { animator.reset(); });
    animator->start();
}
void Tween::updateAt(double timestampMs)
{
    if (animator && animator->update(timestampMs) == juce::Animator::Status::finished) animator.reset();
}

namespace
{
// One entry per component and state; it follows the component's life.
struct Fades final : juce::ComponentListener
{
    // A state that has never changed costs one float; its tween (and its vertical-blank hook) exists
    // only once the state has changed on screen.
    struct Entry
    {
        float settled = 0.0f;
        std::unique_ptr<Tween> tween;
    };
    std::map<std::pair<juce::Component*, State>, Entry> entries;

    float shown(juce::Component& c, State state, bool on)
    {
        const float target = on ? 1.0f : 0.0f;
        if (c.getPeer() == nullptr || !enabled()) return target; // renders and tests see final states
        const auto key = std::make_pair(&c, state);
        auto found = entries.find(key);
        if (found == entries.end())
        {
            const bool first = std::none_of(entries.begin(), entries.end(), [&c](const auto& e) { return e.first.first == &c; });
            if (first) c.addComponentListener(this);
            entries.emplace(key, Entry { target, nullptr });
            return target;
        }
        auto& entry = found->second;
        if (entry.tween == nullptr)
        {
            if (entry.settled == target) return target;
            auto* host = &c;
            entry.tween = std::make_unique<Tween>(c, [host] { host->repaint(); }, entry.settled);
        }
        auto& tween = *entry.tween;
        // Press lands at once and lifts with a fade, so a click always reads as a click.
        if (state == State::press && on) tween.jump(1.0f);
        else tween.set(target, fast, on ? Curve::out : Curve::in, Kind::colour);
        return tween.value();
    }
    void forget(juce::Component& c)
    {
        for (auto it = entries.begin(); it != entries.end();)
            it = it->first.first == &c ? entries.erase(it) : std::next(it);
        c.removeComponentListener(this);
    }
    void componentBeingDeleted(juce::Component& c) override { forget(c); }
    void componentParentHierarchyChanged(juce::Component& c) override { if (c.getPeer() == nullptr) forget(c); }
    static Fades& get() { static Fades instance; return instance; }
};
}

float shown(juce::Component& c, State state, bool on) { return Fades::get().shown(c, state, on); }
}

namespace composer::style::motion
{
namespace
{
class FadeOut final : public juce::Component
{
public:
    FadeOut(juce::Image picture) : image(std::move(picture))
    {
        setInterceptsMouseClicks(false, false);
        setOpaque(false);
    }
    void start(int ms, Curve curve) { opacity.set(0.0f, ms, curve); }
    void paint(juce::Graphics& g) override
    {
        g.setOpacity(opacity.value());
        g.drawImage(image, getLocalBounds().toFloat());
    }
private:
    void step()
    {
        repaint();
        if (opacity.value() > 0.0f) return;
        juce::MessageManager::callAsync([self = juce::Component::SafePointer<juce::Component>(this)]
        { if (self != nullptr) delete self.getComponent(); });
    }
    juce::Image image;
    Tween opacity { *this, [this] { step(); }, 1.0f };
};
}

void crossFade(juce::Component& host, juce::Rectangle<int> area, int ms, Curve curve)
{
    area = area.getIntersection(host.getLocalBounds());
    if (area.isEmpty() || host.getPeer() == nullptr || duration(ms) == 0) return;
    auto* overlay = new FadeOut(host.createComponentSnapshot(area, true));
    overlay->setBounds(area);
    host.addAndMakeVisible(overlay);
    overlay->start(ms, curve);
}
}

namespace composer::style::motion
{
namespace
{
struct Entrances final : juce::ComponentListener
{
    std::map<juce::Component*, std::unique_ptr<Tween>> fading;
    void start(juce::Component& c)
    {
        if (c.getPeer() == nullptr || duration(base) == 0) { c.setAlpha(1.0f); return; }
        auto& tween = fading[&c];
        if (tween == nullptr)
        {
            c.addComponentListener(this);
            auto* host = &c;
            tween = std::make_unique<Tween>(c, [host] { host->setAlpha(Entrances::get().alphaOf(*host)); }, 0.0f);
        }
        tween->jump(0.0f);
        c.setAlpha(0.0f);
        tween->set(1.0f, base);
    }
    float alphaOf(juce::Component& c) const
    {
        const auto it = fading.find(&c);
        return it == fading.end() ? 1.0f : it->second->value();
    }
    void componentBeingDeleted(juce::Component& c) override
    {
        c.removeComponentListener(this);
        fading.erase(&c);
    }
    static Entrances& get() { static Entrances instance; return instance; }
};
}

void fadeIn(juce::Component& c) { Entrances::get().start(c); }
}
