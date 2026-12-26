#include "AmpEngine.h"
#include <fstream>
#include <iostream>
#include <string>
#include <stdexcept>
#include <array>

// Offline renderer consumed by compare_capture.py. IEEE float32 LE streams.
int main(int argc,char** argv) {
    if(argc!=12 && argc!=13) {
        std::cerr<<"Usage: amp_render input.f32 output.f32 rate input_dB gain_v0.10 bass treble master reverb output_dB cab_0_or_1 [tight_0_or_1]\n";return 2;
    }
    try {
        double rate=std::stod(argv[3]);
        if(!std::isfinite(rate)||rate<32000.||rate>192000.)throw std::runtime_error("invalid sample rate");
        auto number=[&](int i,float lo,float hi) {
            float x=std::stof(argv[i]);if(!std::isfinite(x)||x<lo||x>hi)throw std::runtime_error("parameter out of range");return x;
        };
        yodo::Controls c{number(4,-18,18),number(5,0,10),number(6,0,10),number(7,0,10),
                        number(8,0,10),number(9,0,10),number(10,-24,6),number(11,0,1)>.5f,argc==13 && number(12,0,1)>.5f};
        std::ifstream in(argv[1],std::ios::binary);
        std::ofstream out(argv[2],std::ios::binary|std::ios::trunc);
        if(!in||!out)throw std::runtime_error("cannot open streams");
        yodo::AmpEngine amp;amp.prepare(rate,c);
        std::array<float,256> data{};
        float* ptr[]={data.data()};
        while(in.read(reinterpret_cast<char*>(data.data()),sizeof(data))||in.gcount()>0) {
            auto bytes=in.gcount(); if(bytes%sizeof(float)!=0)throw std::runtime_error("incomplete float sample");
            amp.process(ptr,1,1,static_cast<int>(bytes/sizeof(float)));
            out.write(reinterpret_cast<const char*>(data.data()),bytes);
        }
        if(in.bad()||!out)throw std::runtime_error("stream I/O error");
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
