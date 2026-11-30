#include "PluginEditor.h"

namespace amu
{

namespace col
{
    const juce::Colour bg     { 0xff0e0f12 };
    const juce::Colour panel  { 0xff17191e };
    const juce::Colour line   { 0xff2a2d35 };
    const juce::Colour text   { 0xffe6e6e6 };
    const juce::Colour dim    { 0xff8a8f99 };
    const juce::Colour accent { 0xff3dff9a };   // verde neon
    const juce::Colour warn   { 0xffff4d6d };
    const juce::Colour learn  { 0xffffb020 };
}

AutoMixEditor::AutoMixEditor (AutoMixProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    lnf.setColour (juce::ComboBox::backgroundColourId, col::panel);
    lnf.setColour (juce::ComboBox::outlineColourId, col::line);
    lnf.setColour (juce::ComboBox::textColourId, col::text);
    lnf.setColour (juce::ComboBox::arrowColourId, col::accent);
    lnf.setColour (juce::PopupMenu::backgroundColourId, col::panel);
    lnf.setColour (juce::PopupMenu::textColourId, col::text);
    lnf.setColour (juce::PopupMenu::highlightedBackgroundColourId, col::accent.withAlpha (0.25f));
    lnf.setColour (juce::Slider::rotarySliderFillColourId, col::accent);
    lnf.setColour (juce::Slider::rotarySliderOutlineColourId, col::line);
    lnf.setColour (juce::Slider::thumbColourId, col::text);
    lnf.setColour (juce::Slider::textBoxTextColourId, col::text);
    lnf.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    lnf.setColour (juce::ToggleButton::textColourId, col::text);
    lnf.setColour (juce::ToggleButton::tickColourId, col::accent);
    lnf.setColour (juce::TextButton::textColourOffId, col::bg);
    lnf.setColour (juce::Label::textColourId, col::text);
    setLookAndFeel (&lnf);

    styleCombo (modeBox, modeLbl, "MODO");
    styleCombo (roleBox, roleLbl, "INSTRUMENTO");
    styleCombo (genreBox, genreLbl, "GENERO");
    modeBox.addItemList ({ "Faixa", "Master" }, 1);
    for (int i = 0; i < (int) Role::Count; ++i)  roleBox.addItem (juce::String::fromUTF8 (roleNames[i]), i + 1);
    for (int i = 0; i < (int) Genre::Count; ++i) genreBox.addItem (juce::String::fromUTF8 (genreNames[i]), i + 1);

    for (auto* s : { &amountSl, &trimSl })
    {
        s->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
        addAndMakeVisible (*s);
    }
    amountLbl.setText ("INTENSIDADE", juce::dontSendNotification);
    trimLbl.setText ("AJUSTE", juce::dontSendNotification);
    for (auto* l : { &amountLbl, &trimLbl })
    {
        l->setJustificationType (juce::Justification::centred);
        l->setFont (juce::FontOptions (11.0f, juce::Font::bold));
        l->setColour (juce::Label::textColourId, col::dim);
        addAndMakeVisible (*l);
    }

    addAndMakeVisible (activeBtn);
    learnBtn.setColour (juce::TextButton::buttonColourId, col::accent);
    learnBtn.onClick = [this] { proc.toggleGlobalLearn(); };
    addAndMakeVisible (learnBtn);

    statusLbl.setJustificationType (juce::Justification::topLeft);
    statusLbl.setFont (juce::FontOptions (13.0f));
    statusLbl.setColour (juce::Label::textColourId, col::text);
    addAndMakeVisible (statusLbl);

    modeAtt   = std::make_unique<CA> (proc.apvts, "mode", modeBox);
    roleAtt   = std::make_unique<CA> (proc.apvts, "role", roleBox);
    genreAtt  = std::make_unique<CA> (proc.apvts, "genre", genreBox);
    amountAtt = std::make_unique<SA> (proc.apvts, "amount", amountSl);
    trimAtt   = std::make_unique<SA> (proc.apvts, "trim", trimSl);
    activeAtt = std::make_unique<BA> (proc.apvts, "active", activeBtn);

    setSize (600, 400);
    startTimerHz (20);
}

AutoMixEditor::~AutoMixEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void AutoMixEditor::styleCombo (juce::ComboBox& b, juce::Label& l, const juce::String& t)
{
    l.setText (t, juce::dontSendNotification);
    l.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    l.setColour (juce::Label::textColourId, col::dim);
    addAndMakeVisible (l);
    addAndMakeVisible (b);
}

void AutoMixEditor::resized()
{
    auto r = getLocalBounds().reduced (16);
    r.removeFromTop (44);   // titulo

    auto row = r.removeFromTop (52);
    const int w = row.getWidth() / 3;
    auto place = [] (juce::Rectangle<int> a, juce::Label& l, juce::ComboBox& b)
    {
        a = a.reduced (4, 0);
        l.setBounds (a.removeFromTop (18));
        b.setBounds (a.removeFromTop (28));
    };
    place (row.removeFromLeft (w), modeLbl, modeBox);
    place (row.removeFromLeft (w), roleLbl, roleBox);
    place (row, genreLbl, genreBox);

    r.removeFromTop (10);
    auto mid = r.removeFromTop (120);
    auto knobs = mid.removeFromLeft (200);
    auto k1 = knobs.removeFromLeft (100), k2 = knobs;
    amountLbl.setBounds (k1.removeFromTop (16)); amountSl.setBounds (k1);
    trimLbl.setBounds (k2.removeFromTop (16));   trimSl.setBounds (k2);

    auto right = mid.reduced (8, 0);
    learnBtn.setBounds (right.removeFromTop (48));
    right.removeFromTop (8);
    activeBtn.setBounds (right.removeFromTop (24).removeFromLeft (100));

    r.removeFromTop (10);
    meterArea = r.removeFromTop (54);
    r.removeFromTop (8);
    statusLbl.setBounds (r);
}

void AutoMixEditor::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);
    auto top = getLocalBounds().reduced (16).removeFromTop (40);
    g.setColour (col::accent);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("AUTOMIX", top.removeFromLeft (110), juce::Justification::centredLeft);
    g.setColour (col::text);
    g.drawText ("UNDERGROUND", top.removeFromLeft (170), juce::Justification::centredLeft);

    g.setFont (juce::FontOptions (12.0f));
    g.setColour (col::dim);
    juce::String info;
    const auto nm = proc.trackName();
    if (nm.isNotEmpty()) info << "Faixa: " << nm << "   ";
    info << (proc.isMaster() ? "Master" : juce::String::fromUTF8 (roleNames[(int) proc.effectiveRole()]))
         << " | " << juce::String::fromUTF8 (genreNames[(int) proc.effectiveGenre()])
         << " | " << proc.instanceCount() << " instancias";
    g.drawText (info, top, juce::Justification::centredRight);

    // medidores
    auto m = meterArea;
    g.setColour (col::panel);
    g.fillRoundedRectangle (m.toFloat(), 6.0f);
    m = m.reduced (10, 8);

    auto bar = [&] (juce::Rectangle<int> a, const juce::String& name, float norm, juce::Colour c, const juce::String& val)
    {
        g.setColour (col::dim);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (name, a.removeFromLeft (90), juce::Justification::centredLeft);
        auto v = a.removeFromRight (110);
        g.setColour (col::line);
        g.fillRoundedRectangle (a.toFloat().reduced (0, 4), 3.0f);
        g.setColour (c);
        g.fillRoundedRectangle (a.toFloat().reduced (0, 4).withWidth ((float) a.getWidth() * juce::jlimit (0.0f, 1.0f, norm)), 3.0f);
        g.setColour (col::text);
        g.drawText (val, v, juce::Justification::centredRight);
    };

    const float tgt = proc.targetLufs();
    auto r1 = m.removeFromTop (m.getHeight() / 2);
    bar (r1, "LOUDNESS", (shownShort + 40.0f) / 40.0f, std::abs (shownShort - tgt) < 2.0f ? col::accent : col::learn,
         juce::String (shownShort, 1) + " / " + juce::String (tgt, 1) + " LUFS");
    const float red = std::max (shownGr, shownDuck);
    bar (m, proc.isMaster() ? "REDUCAO" : "COMP / DUCK", red / 12.0f, col::warn,
         proc.isMaster() ? juce::String (shownGr, 1) + " dB" : juce::String (shownGr, 1) + " / " + juce::String (shownDuck, 1) + " dB");
}

void AutoMixEditor::timerCallback()
{
    const float s = std::max (-60.0f, proc.outShortLufs());
    shownShort = shownShort + 0.3f * (s - shownShort);
    shownGr = std::max (proc.gainReductionDb(), shownGr * 0.85f);
    shownDuck = std::max (proc.duckDb(), shownDuck * 0.85f);

    const bool learning = proc.isLearning();
    learnBtn.setButtonText (learning ? "PARAR E APLICAR" : "APRENDER");
    learnBtn.setColour (juce::TextButton::buttonColourId, learning ? col::learn : col::accent);
    roleBox.setEnabled (! proc.isMaster());
    statusLbl.setText (proc.statusText(), juce::dontSendNotification);
    repaint();
}

} // namespace amu
