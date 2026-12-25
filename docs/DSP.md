# First-pass voicing

The target is the playing experience of a small British combo; prioritise dynamic clean sounds and the breakup threshold rather than high gain.

## Signal flow

Input trim → 4× FIR interpolation → coupling high-pass → broad low/high contour → asymmetric preamp saturation → interstage coupling / bandwidth → second stage with envelope-derived compression → DC rejection → FIR decimation → optional speaker-shaped filter → parallel room ambience → output trim.

Seven controls are smoothed over an 18 ms time constant, including a cabinet crossfade. The processing path is per-channel, with distinct room delay timings for mono-to-stereo or stereo guitar. The stereo amp dynamics are independent. Delay memory is allocated only at prepare time. No disk reads, model parsing or network calls occur during processing. The core is dependency-free C++20.

The four-times oversampler is a pair of 65-tap Blackman-windowed sinc FIRs, each delayed 32 oversampled samples. The decimated output has 16 host samples' algorithmic delay. It mitigates aliasing but is not a brick-wall filter. Room and the speaker contour will introduce frequency-dependent phase; no extra fixed latency is reported.

The amplifier approximation is not a circuit solver. The two nonlinear curves, sag, shaping filters, potentiometer tapers and the cab resonances are original estimates. The cab does not reproduce a measured example of any real 10-inch speaker. The remaining planned work is capture-based voicing, evaluating feel with real DI guitar (not recordings of copyrighted songs), aliasing performance, gain calibration, cabinet IR support and possibly a parameter-conditioned model. NAM fixed-setting models cannot directly change physical knob positions.

## Validation

The stand-alone checks exercise 44.1/48/88.2/96 kHz, oversampling impulse latency and DC gain, block-size invariance, silence, finite output, gain progression (harmonics), bass/treble/cab behaviour, reverb tail and stereo/missing input handling. The JUCE wrapper check exercises parameters, state recall, audio processing and editor creation. Real DAW testing and listening on a Mac still need to happen.
