# v0.12 clean and edge voicing

The target is the playing experience of a small British combo; prioritise dynamic clean sounds and the breakup threshold rather than high gain.

## Signal flow

Input trim → 4× FIR interpolation → coupling high-pass → broad low/high contour → asymmetric preamp saturation → interstage coupling / bandwidth → second stage with envelope-derived compression → DC rejection → gain-dependent presence → FIR decimation → parallel room ambience → optional built-in cabinet or IR → output trim.

Continuous controls are smoothed over an 18 ms time constant, including a cabinet crossfade. The processing path is per-channel, with distinct room delay timings for mono-to-stereo or stereo guitar. The stereo amp dynamics are independent. Delay memory is allocated only at prepare time. No disk reads, model parsing or network calls occur during processing. The core is dependency-free C++20.

The four-times oversampler is a pair of 65-tap Blackman-windowed sinc FIRs, each delayed 32 oversampled samples. The decimated output has 16 host samples' algorithmic delay. It mitigates aliasing but is not a brick-wall filter. Room and the speaker contour will introduce frequency-dependent phase; no extra fixed latency is reported.

The amplifier approximation is not a circuit solver. The two nonlinear curves, sag, shaping filters, potentiometer tapers and the cab resonances are original estimates. The cab does not reproduce a measured example of any real 10-inch speaker. The remaining planned work is evaluating feel with real DI guitar (not recordings of copyrighted songs), aliasing performance, gain calibration and possibly a parameter-conditioned model. NAM fixed-setting models cannot directly change physical knob positions.

## Gain and voicing

The v0.10 dial maps position g (0–10) onto the previous normalised gain x = (g/10)^2.070434545. Drive then follows the unchanged curve 1.5 + 3x + 53x². A new dial position of 4.0 thus gives the same drive as legacy 1.5; the endpoints and captured preset voicings are unchanged. Between drive multipliers 6 and 17 the preamp bias and envelope feedback increase smoothly. The same transition shifts post-stage emphasis from 3.9 kHz toward 2.05 kHz. Both filters stay active to prevent stale state during automation. Bass boost increases with drive while lower Bass settings keep the attack lean. The cabinet has a mild midrange cut to avoid stacking the old presence boost on the new contour.

The envelope follows rectified interstage amplitude with an 18 Hz one-pole filter (about 9 ms). This is a playing-response approximation. The model does not identify individual physical causes of compression.

## Tight edge

The optional voice blends in a 128 Hz second-order high-pass ahead of saturation. It lowers both stage offsets to favour odd harmonics, adds drive and envelope feedback, and replaces the presence peaks with a broad high shelf. The switch is smoothed and both filter paths run continuously. Cabinet and reverb remain independent.

Use the tight preset with the offline comparison tool and disable Cabinet for a direct amp comparison. The reference was poingg’s AC-10 Edge Of Breakup DI. Input voltage calibration is unknown. The independent WaveNet evaluation is intended for relative comparison only.

Amp Reverb is appended to the host parameter list. Missing values restore Original Reverb. A 35 ms linear crossfade blends the returns while both models keep processing, including when switching mid-tail. This costs extra CPU and keeps the signal latency at 16 samples.

Princeton Spring uses the YodoPrinceton bcf9ba8 tank with unequal travel times, dispersion, scattering and frequency-dependent losses. Before averages four driven interstage samples per input sample and interpolates the wet return into the Vox compression stage. After drives an independent tank from the cabinet output. Both use the Princeton level taper.

For Original Reverb, the default flow above places Reverb before the cabinet. After cab sends the filtered signal to a second room before Output. Smoothed sends allow the previous tail to decay. For static linear filters, the two positions can sound identical. Changes during a ringing tail are easier to hear.

## Cabinet impulse responses

The plug-in uses JUCE zero-latency convolution before output trim. The built-in filter stays active for a 15 ms crossfade. Replacing an active IR fades through the built-in cabinet. The existing cabinet bypass applies to either choice. The standalone calibration renderer retains the built-in and bypass paths.

The loader prepares a separate engine outside the audio callback. Processing uses fixed chunks of up to 256 samples and a nonblocking swap. The session embeds the original file and selected mode. A project without IR data uses the original cabinet.

## Validation

The stand-alone checks exercise 44.1/48/88.2/96 kHz, oversampling impulse latency and DC gain, block-size invariance, silence, finite output, gain progression (harmonics), bass/treble/cab behaviour, reverb tail and stereo/missing input handling. The JUCE wrapper check exercises parameters, state recall, audio processing and editor creation. Real DAW testing and listening on a Mac still need to happen.

## Post-amp stage

The plugin runs one of WoodenChest, kWoodRoom, kRockstar2 or kGuitarHall2 after the amp engine including cabinet and output trim. The offline renderer remains amp-only. WoodenChest keeps its original 15 ms Mix/Resonance smoothing. The three new models retain Airwindows' original feedback, early reflection and undersampling networks; the host applies their linear wet/dry blend with a 20 ms ramp. All engines own preallocated delay storage; only the selected network runs, including at zero Mix. Mono uses identical inputs and averages wet returns. Model changes fade through dry and reset the destination network, avoiding old tails reappearing. The dry path adds no latency. The standalone tests check all four at 44.1–192 kHz, including bypass, wet tails, stereo/mono, switch behavior, and parameter automation.

## Tuner

With the editor open and Tuner active, a fixed-size ring stores a copy of the input before trim. The display thread analyses the stronger channel using a normalised periodic difference and parabolic lag interpolation. No tuner data is mixed into the output. The detector is designed for single notes.

