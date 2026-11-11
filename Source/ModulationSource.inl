// D59.4: included inside Tracktion's AutomatableParameter.cpp (namespace tracktion::engine) by the
// build-local TU, after AutomationModifierSource. See Source/Modulation.h.
struct ComposerModulationAssignment : public AutomatableParameter::ModifierAssignment
{
    ComposerModulationAssignment (Edit& e, const juce::ValueTree& v)
        : ModifierAssignment (e, v), source (EditItemID::fromProperty (v, IDs::source))
    {
        curveKind.referTo (state, ::composer::modulation::curveProperty, nullptr, 0);
        invert.referTo (state, ::composer::modulation::invertProperty, nullptr, false);
    }

    bool isForModifierSource (const AutomatableParameter::ModifierSource& m) const override
    {
        auto* output = dynamic_cast<const ::composer::modulation::Output*> (&m);
        return output != nullptr && output->modulatorID() == source;
    }

    const EditItemID source;
    juce::CachedValue<int> curveKind;
    juce::CachedValue<bool> invert;
};

struct ComposerModulationSource : public AutomationModifierSource,
                                  private juce::AsyncUpdater
{
    ComposerModulationSource (const AutomatableParameter& p, const juce::ValueTree& v)
        : AutomationModifierSource (new ComposerModulationAssignment (p.getEdit(), v)),
          edit (p.getEdit())
    {
        // During undo the assignment can return before its node: look again once the step is done.
        if (! resolve())
            triggerAsyncUpdate();
    }

    ~ComposerModulationSource() override { cancelPendingUpdate(); }

    AutomatableParameter::ModifierSource* getModifierSource() override { return output.load(); }
    float getValueAt (TimePosition) override        { return value(); }
    bool isEnabledAt (TimePosition) override        { return true; }
    void setPosition (TimePosition) override        {}
    bool isEnabled() override                       { return output.load() != nullptr; }
    float getCurrentValue() override                { return value(); }

private:
    bool resolve()
    {
        auto plugin = edit.getPluginCache().getPluginFor (EditItemID::fromProperty (state, IDs::source));

        if (auto* o = dynamic_cast<::composer::modulation::Output*> (plugin.get()))
        {
            keepAlive = plugin;
            output.store (o);
            return true;
        }

        return false;
    }

    void handleAsyncUpdate() override { resolve(); }

    float value()
    {
        auto* o = output.load();

        if (o == nullptr || ! o->modulationOn())
            return 0.0f;

        auto& a = static_cast<ComposerModulationAssignment&> (*assignment);
        return ::composer::modulation::contribution (o->modulationValue(), o->modulationBipolar(),
                                                     a.value.get(), a.curveKind.get(), a.invert.get());
    }

    Edit& edit;
    Plugin::Ptr keepAlive;
    std::atomic<::composer::modulation::Output*> output { nullptr };
};

