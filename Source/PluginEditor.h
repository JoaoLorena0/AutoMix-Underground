#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace amu
{

class AutoMixEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit AutoMixEditor (AutoMixProcessor&);
    ~AutoMixEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void styleCombo (juce::ComboBox&, juce::Label&, const juce::String&);

    AutoMixProcessor& proc;
    juce::LookAndFeel_V4 lnf;

    juce::ComboBox modeBox, roleBox, genreBox;
    juce::Label modeLbl, roleLbl, genreLbl;
    juce::Slider amountSl, trimSl;
    juce::Label amountLbl, trimLbl;
    juce::ToggleButton activeBtn { "Ativo" };
    juce::TextButton learnBtn { "APRENDER" };
    juce::Label statusLbl;

    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<CA> modeAtt, roleAtt, genreAtt;
    std::unique_ptr<SA> amountAtt, trimAtt;
    std::unique_ptr<BA> activeAtt;

    float shownShort = -60, shownGr = 0, shownDuck = 0;
    juce::Rectangle<int> meterArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AutoMixEditor)
};

} // namespace amu
