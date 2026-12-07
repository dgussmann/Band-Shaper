# Band Shaper

A multiband compressor / expander plug-in (VST3 + AU, macOS Apple Silicon) by dgussmann.

* Up to **6 freely placed bands** (bell, low or high), each one **downward or upward compression or expansion**
* Per band: threshold, ratio (to ∞), range, knee, attack, release, gain, stereo / mid / side / left / right, stereo link
* **Sidechain**: internal or external, with a "free" sidechain band that listens to a different frequency range
* **Dynamic Phase** (zero latency, phase changes only while a band is working) or **Linear Phase** processing
* Global lookahead, mix 0–200 %, output, A/B compare, undo/redo, 12 factory presets
* Interactive spectrum display: double-click to add a band, drag to move, scroll to change width, double-click a band to delete, right-click for options

`Tests/SelfTest.cpp` measures the engine (gain amounts, null tests, linear-phase symmetry, sidechain, stability) and runs in CI on every build.
