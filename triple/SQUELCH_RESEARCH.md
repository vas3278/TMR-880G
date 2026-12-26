# v0.3.0 squelch research
References:
- Gonzalez and McClellan, A Hybrid VOX System Using Emulated Hardware Behaviors (2012): https://www.thinkmind.org/articles/icdt_2012_5_50_20080.pdf
- Envelope syllabic rate detector: https://patents.google.com/patent/US4484344A/en
- Multiband squelch: https://patents.justia.com/patent/6397050
- https://www.pa3fwm.nl/technotes/tn16e.html

Current detector uses intra-window amplitude delta/span and historical excess, not direct syllabic-band filtering. Raw BK4819 amplitude is not PCM. Verify register semantics and sampling timing before calibration.
Candidate: per-slot fast/slow exponential filters on mean voice amplitude, with timestamp-aware coefficients, nominal 8 and 0.8 Hz corners; normalized difference energy, persistence, noise/glitch veto and onset path. Treat gaps as missing observations, reset after long gaps. Never infer audio spectral content from register samples. Compare against existing detector on captured labeled data before replacing it.
AUTO: adaptive carrier/noise quality; SYL: modulation evidence with hang. SQL=0 and manual monitor bypass detector, TX retains priority. No threshold calibration from synthetic data alone.
Metrics: false opens per minute, missed utterances, onset latency, hang time, channel scan gaps. Include steady tone, random noise, impulses, speech, music, weak signal, and post-TX recovery.
