#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "PixelUI.h"

namespace amu
{

// Interface estilo PS1: tela de 240x200 ampliada 3x, com o "Grave" (o sapinho DJ low poly)
// dancando no meio de um cenario noturno.
class AutoMixEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit AutoMixEditor (AutoMixProcessor&);
    ~AutoMixEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override {}

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMove (const juce::MouseEvent&) override;

    static constexpr int LW = 240, LH = 200, SCALE = 3;
    void tickForPreview (int frames) { for (int i = 0; i < frames; ++i) timerCallback(); }
    void setInfoForPreview (bool b) { showInfo = b; }

private:
    void timerCallback() override;
    void render();
    void renderScene (int sx, int sy, int sw, int sh);
    void drawHud();
    void drawButton (int cx, int cy, int r, px::u32 colour, const std::string& label, bool pressed, bool lit);
    void drawKnob (int cx, int cy, const char* label, float norm);
    void drawSelector (int x, int y, int w, const std::string& text, bool enabled);
    void drawInfo();

    enum class Hit { None, TabTrack, TabMaster, GenrePrev, GenreNext, RolePrev, RoleNext, KnobAmount, KnobTrim, BtnActive, BtnLearn, BtnInfo, ExtToggle, EqToggle, TabVoice, KeyPrev, KeyNext };
    Hit hitAt (juce::Point<int> logical) const;
    struct KnobSpec { const char* id; float lo, hi, def, wheel; };
    KnobSpec knobSpec (Hit h) const;
    KnobSpec dragSpec { "amount", 0.0f, 100.0f, 100.0f, 5.0f };
    void stepChoice (const char* id, int delta, int minIdx);
    void setParam (const char* id, float value);

    AutoMixProcessor& proc;
    juce::TextEditor voiceInput;
    juce::String lastReply;
    float replyTimer = 0.0f;
    void layoutVoiceInput();
    px::Canvas cv;
    px::Raster rs;
    juce::Image img;
    px::Mesh sphere, sphereLo, box, cyl6, cyl10, floorA, floorB;

    double t = 0.0;
    float beat = 0.0f, levelEnv = 0.0f, blink = 0.0f, nextBlink = 3.0f;
    float shownShort = -60.0f, shownGr = 0.0f;
    bool showInfo = false;
    Hit pressed = Hit::None, hover = Hit::None;
    float dragStartValue = 0.0f;
    int dragStartY = 0;
    std::array<juce::Point<int>, 40> stars {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AutoMixEditor)
};

} // namespace amu
