/*
  Superalloy 2 — snapshotSuperalloy2.cpp
  Renders the real plugin editor off-screen to PNG for a few metals and Gate positions.
  Usage: snapshotSuperalloy2 <out-dir>
*/
#include <juce_gui_basics/juce_gui_basics.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File dir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    Superalloy2AudioProcessor proc;
    proc.prepareToPlay (352800.0, 512);
    struct Shot { int metal; int gate; bool bypass; };
    for (const Shot s : { Shot { 2, 1, false }, Shot { 7, 0, false }, Shot { 11, 1, false }, Shot { 12, 2, false }, Shot { 0, 1, true } })
    {
        auto* mp = proc.apvts.getParameter ("metal");
        mp->setValueNotifyingHost (mp->convertTo0to1 ((float) s.metal));
        auto* gp = proc.apvts.getParameter ("gate");
        gp->setValueNotifyingHost (gp->convertTo0to1 ((float) s.gate));
        proc.apvts.getParameter ("bypass")->setValueNotifyingHost (s.bypass ? 1.0f : 0.0f);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditorAndMakeActive());
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::File f = dir.getChildFile ("Superalloy2_gui_" + juce::String (s.metal) + "_" + juce::String (s.gate) + ".png");
        f.deleteFile();
        juce::FileOutputStream os (f);
        juce::PNGImageFormat().writeImageToStream (img, os);
        proc.editorBeingDeleted (ed.get());
    }
    return 0;
}
