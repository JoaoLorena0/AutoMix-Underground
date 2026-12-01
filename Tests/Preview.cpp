// Gera PNGs da interface para conferir o visual sem abrir um DAW.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace amu;

static void feed (AutoMixProcessor& p, int blocks, double& ph)
{
    juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
    for (int k = 0; k < blocks; ++k)
    {
        for (int i = 0; i < 512; ++i)
        {
            const double tb = std::fmod (ph / 48000.0, 0.47);
            const float x = (float) (0.8 * std::exp (-tb / 0.2) * std::sin (2 * 3.14159 * 55.0 * ph / 48000.0));
            b.setSample (0, i, x); b.setSample (1, i, x); ph += 1;
        }
        p.processBlock (b, m);
    }
}

static void shot (AutoMixEditor& ed, const char* file)
{
    auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f);
    juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile (file);
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("salvo %s\n", f.getFullPathName().toRawUTF8());
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    double ph = 0;
    AutoMixProcessor p;
    p.setTrackNameForTest ("Kick");
    p.setPlayConfigDetails (2, 2, 48000, 512);
    p.prepareToPlay (48000, 512);
    std::unique_ptr<AutoMixEditor> ed (dynamic_cast<AutoMixEditor*> (p.createEditor()));

    ed->tickForPreview (5);
    shot (*ed, "ui_dormindo.png");

    p.toggleGlobalLearn();
    feed (p, 300, ph);
    ed->tickForPreview (12);
    shot (*ed, "ui_ouvindo.png");

    p.toggleGlobalLearn();
    feed (p, 600, ph);
    ed->tickForPreview (3);
    shot (*ed, "ui_feliz.png");

    // modo VOZ
    {
        auto* m = p.apvts.getParameter ("mode"); m->setValueNotifyingHost (m->convertTo0to1 (2.0f));
        p.applyVoiceText ("faz a minha voz ficar mais brilhante, com reverb de igreja e autotune forte em la menor");
        ed->tickForPreview (3);
        shot (*ed, "ui_voz.png");
        m->setValueNotifyingHost (m->convertTo0to1 (0.0f));
        ed->tickForPreview (2);
    }
    ed->setInfoForPreview (true);
    ed->tickForPreview (1);
    shot (*ed, "ui_info.png");
    return 0;
}
