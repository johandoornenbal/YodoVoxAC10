#pragma once
#include <JuceHeader.h>

// File decoding, resampling, allocation and destruction stay off the audio callback.
class CabinetIR {
    using Convolution=juce::dsp::Convolution;
    juce::CriticalSection settings;
    juce::MemoryBlock bytes;
    juce::String name,sourcePath;
    bool selected=false;
    double rate=0;
    int channels=2;
    juce::SpinLock exchange;
    std::unique_ptr<Convolution> current,pending;
    bool replacing=false,enabled=false;
    juce::SmoothedValue<float> blend;

    bool install(juce::MemoryBlock data,juce::String label,bool use,bool preparing=false) {
        const juce::ScopedLock lock(settings);
        std::unique_ptr<Convolution> next;
        if(data.getSize()) {
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(
                std::make_unique<juce::MemoryInputStream>(data,false)));
            if(!reader || reader->numChannels<1 || reader->numChannels>2 ||
               !(reader->sampleRate>=8000 && reader->sampleRate<=384000) ||
               reader->lengthInSamples<1 || reader->lengthInSamples>reader->sampleRate*2) return false;
            juce::AudioBuffer<float> samples(static_cast<int>(reader->numChannels),static_cast<int>(reader->lengthInSamples));
            if(!reader->read(&samples,0,samples.getNumSamples(),0,true,true)) return false;
            float peak=0;
            for(int c=0;c<samples.getNumChannels();++c)
                for(int i=0;i<samples.getNumSamples();++i) {
                    const float x=samples.getSample(c,i);
                    if(!std::isfinite(x)) return false;
                    peak=std::max(peak,std::abs(x));
                }
            if(peak<1.e-8f || peak>100.f) return false;
            if(rate>0) {
                next=std::make_unique<Convolution>();
                next->loadImpulseResponse(std::move(samples),reader->sampleRate,Convolution::Stereo::yes,
                                          Convolution::Trim::no,Convolution::Normalise::yes);
                next->prepare({rate,256,static_cast<juce::uint32>(channels)});
            }
        } else { use=false; label.clear(); }
        name=label; bytes=std::move(data); selected=use;
        if(preparing) {
            current=std::move(next); pending.reset(); replacing=false; enabled=use;
            blend.reset(rate,.015); blend.setCurrentAndTargetValue(use?1.f:0.f);
        } else {
            const juce::SpinLock::ScopedLockType guard(exchange);
            pending.swap(next); replacing=true; enabled=use;
        }
        return true;
    }
public:
    bool load(const juce::File& file) {
        juce::MemoryBlock data;
        if(file.getSize()<=0 || file.getSize()>8*1024*1024 || !file.loadFileAsData(data) || !data.getSize()) return false;
        const juce::ScopedLock lock(settings);
        if(!install(std::move(data),file.getFileName(),true)) return false;
        sourcePath=file.getFullPathName();
        return true;
    }
    bool stepFile(int direction) {
        juce::String path;
        { const juce::ScopedLock lock(settings); path=sourcePath; }
        if(!juce::File::isAbsolutePath(path)) return false;
        const juce::File anchor(path);
        auto files=anchor.getParentDirectory().findChildFiles(
            juce::File::findFiles|juce::File::ignoreHiddenFiles,false,"*");
        files.removeIf([](const juce::File& f){return !f.hasFileExtension("wav;aif;aiff;flac");});
        if(files.isEmpty()) return false;
        auto less=[](const juce::File& a,const juce::File& b) {
            const auto x=a.getFileName(),y=b.getFileName();
            const auto order=x.compareNatural(y);
            return order==0 ? x<y : order<0;
        };
        std::sort(files.begin(),files.end(),less);
        int index=static_cast<int>(std::lower_bound(files.begin(),files.end(),anchor,less)-files.begin());
        if(direction>0 && (index==files.size() || files[index]!=anchor)) --index;
        for(int i=0;i<files.size();++i) {
            index=(index+direction+files.size())%files.size();
            if(files[index]!=anchor && load(files[index])) return true;
        }
        return false;
    }
    void select(bool use) {
        const juce::ScopedLock lock(settings);
        const juce::SpinLock::ScopedLockType guard(exchange);
        selected=enabled=use && bytes.getSize()>0;
    }
    juce::String status(bool& use,bool& canBrowse) {
        const juce::ScopedLock lock(settings);
        use=selected; canBrowse=sourcePath.isNotEmpty(); return name;
    }
    void save(juce::ValueTree& tree) {
        const juce::ScopedLock lock(settings);
        if(bytes.getSize()) {
            tree.setProperty("irAudio",bytes.toBase64Encoding(),nullptr);
            tree.setProperty("irPath",sourcePath,nullptr);
            tree.setProperty("irName",name,nullptr);
            tree.setProperty("irSelected",selected,nullptr);
        }
    }
    void restore(const juce::ValueTree& tree) {
        juce::MemoryBlock data;
        const juce::ScopedLock lock(settings);
        const auto encoded=tree["irAudio"].toString();
        if(encoded.isEmpty() || encoded.length()>12000000 ||
           encoded.upToFirstOccurrenceOf(".",false,false).getLargeIntValue()<1 ||
           encoded.upToFirstOccurrenceOf(".",false,false).getLargeIntValue()>8388608 ||
           !data.fromBase64Encoding(encoded) || !install(std::move(data),tree["irName"].toString(),bool(tree["irSelected"])))
            install({}, {},false);
        sourcePath=bytes.getSize()?tree["irPath"].toString():juce::String{};
    }
    void prepare(double sr,int count) {
        const juce::ScopedLock lock(settings);
        rate=sr; channels=count;
        install(bytes,name,selected,true);
    }
    void process(float** audio,int count,int n,float* mix) noexcept {
        {
            const juce::SpinLock::ScopedTryLockType guard(exchange);
            if(guard.isLocked()) {
                // Fade through the built-in cabinet on replacement. Retire the old
                // engine by swapping ownership, never deleting on the audio thread.
                if(replacing && blend.getCurrentValue()==0.f) {
                    current.swap(pending); replacing=false;
                }
                blend.setTargetValue(current && enabled && !replacing?1.f:0.f);
            }
        }
        if(current) {
            juce::dsp::AudioBlock<float> block(audio,static_cast<size_t>(count),static_cast<size_t>(n));
            juce::dsp::ProcessContextReplacing<float> context(block);
            current->process(context);
        }
        for(int i=0;i<n;++i) mix[i]=blend.getNextValue();
    }
};
