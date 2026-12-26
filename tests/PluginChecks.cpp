#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <iostream>
#include <memory>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
#define REQUIRE(x) do { if(!(x)) { std::cerr<<"Failed: " #x "\n";return 1; } } while(false)

int main(int argc,char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    std::unique_ptr<juce::AudioProcessor> p(createPluginFilter());
    REQUIRE(p && p->hasEditor() && p->getLatencySamples()==16);
    REQUIRE(p->getParameters().size()==12);
    auto params=p->getParameters();
    REQUIRE(params[8]->getValue()==0.f);
    REQUIRE(params[11]->getValue()==0.f);
    params[11]->setValueNotifyingHost(.08f);
    params[8]->setValueNotifyingHost(1.f);
    params[1]->setValueNotifyingHost(.43f);
    juce::MemoryBlock state;p->getStateInformation(state);REQUIRE(state.getSize()>0);
    params[11]->setValueNotifyingHost(0.f);
    params[8]->setValueNotifyingHost(0.f);
    params[1]->setValueNotifyingHost(.9f);p->setStateInformation(state.getData(),static_cast<int>(state.getSize()));
    REQUIRE(params[8]->getValue()==1.f);
    REQUIRE(std::abs(params[11]->getValue()-.08f)<.001f);
    REQUIRE(std::abs(params[1]->getValue()-.43f)<.002f);
    for(double sr:{44100.,48000.,96000.}) {
        p->prepareToPlay(sr,128);juce::AudioBuffer<float> buffer(2,128);juce::MidiBuffer midi;
        float peak=0.f;
        for(int block=0;block<16;++block) {
            for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i)
                buffer.setSample(ch,i,.2f*std::sin(2.*3.141592653589793*440.*(block*128+i)/sr));
            p->processBlock(buffer,midi);
            for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i) {
                REQUIRE(std::isfinite(buffer.getSample(ch,i)));
                peak=std::max(peak,std::abs(buffer.getSample(ch,i)));
            }
        }
        REQUIRE(peak>.005f);p->releaseResources();
    }
    // Editor creation and destruction on the JUCE message thread.
    auto editor=std::unique_ptr<juce::AudioProcessorEditor>(p->createEditor());
    REQUIRE(editor && editor->getWidth()==820 && editor->getHeight()==554);
    REQUIRE(editor->getNumChildComponents()>=9);
    if(argc==2) {
        auto* menu=editor->findChildWithID("preset");
        REQUIRE(menu);
        static_cast<juce::ComboBox*>(menu)->setSelectedId(6,juce::sendNotificationSync);
        auto image=editor->createComponentSnapshot(editor->getLocalBounds(),true,2.f);
        juce::FileOutputStream stream(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]));
        REQUIRE(stream.openedOk() && stream.setPosition(0) && stream.truncate().wasOk());
        REQUIRE(juce::PNGImageFormat().writeImageToStream(image,stream));
    }
    std::cout<<"Plugin checks passed\n";
}
