# Queen Elmyra Expanded

Eight-voice, 24-oscillator experimental synthesizer. C++20, JUCE 9, CMake.
Version 1.0.0 for Windows. Manual: `docs/Uputstvo.pdf`.

- `docs/IMPLEMENTATION_PLAN.md`: architecture, risks and all ten phases
- `Installer/`: the Windows installer and its test
- `docs/PHASE_REPORT.md`: what works, what was tested, what remains

## Build

You need CMake 3.22 or newer and Git. JUCE 9.0.7 is downloaded automatically.
To use your own copy, add `-DQEX_JUCE_DIR=/path/to/JUCE`.

### macOS (Apple Silicon and Intel)

Install Xcode from the App Store and open it once. Then:

```
cmake -S . -B build -G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0
cmake --build build --config Release
```

This makes one universal plugin for both processors. For one processor only,
use `arm64` or `x86_64` alone.

### Windows x64

Install Visual Studio 2022 with "Desktop development with C++". Then:

```
cmake -S . -B build -A x64
cmake --build build --config Release
```

### Linux x64

```
sudo apt install build-essential cmake git libasound2-dev libx11-dev libxext-dev libxrandr-dev \
     libxinerama-dev libxcursor-dev libxi-dev libfreetype-dev libfontconfig1-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

### Automatic builds

Push the project to GitHub. `.github/workflows/build.yml` builds and tests it on
Windows. macOS and Linux are switched off for now; one line each in that file turns them on.
Download the results from the run's "Artifacts" section.

## Install

On Windows, use the installer: open the newest run under **Actions** on GitHub and download
`QueenElmyraExpanded-Installer`. To build it yourself: `iscc Installer\setup.iss` (Inno Setup 6).

Without the installer: the results are in `build/QueenElmyraExpanded_artefacts/Release/`.

| System | VST3 | AU |
|---|---|---|
| macOS | `~/Library/Audio/Plug-Ins/VST3/` | `~/Library/Audio/Plug-Ins/Components/` |
| Windows | `C:\Program Files\Common Files\VST3\` | |
| Linux | `~/.vst3/` | |

Rescan plugins in your DAW afterwards. The builds are not signed. macOS may block
a copy that you downloaded rather than built yourself.

## Test

```
ctest --test-dir build -C Release --output-on-failure --parallel 4
```

| Test | Checks |
|---|---|
| `dsp_1` to `dsp_4` | The engine: about 9600 checks at all six sample rates, plus CPU load |
| `presets` | All 300 factory presets: audible, safe, equally loud, different from one another |
| `soak` | Three minutes of random playing. `qex_soak 240` plays four hours |
| `panel` | Every parameter has one working control; linked editing; patch files |
| `vst3_host` | Loads the finished VST3 as a DAW does: sound, state, mono/stereo, 32/64-bit |

`build/qex_render demo.wav` renders the starter patches to a file.

To build only the engine and its tests, without JUCE: `-DQEX_BUILD_PLUGIN=OFF`.

## Using the panel

- **Edit all voices** is on by default, so the instrument behaves like a normal
  polyphonic synth. Turn it off to give each voice its own sound.
- **Copy to all** copies the selected voice to the other seven.
- Dimmed controls have no effect with the current settings.
- Click the instrument's name to choose the size of the panel.
- Right-click a knob or fader for **MIDI Learn**.
- Point at a knob to see its value. Double-click to reset it.
- **Serial** and **Hybrid** routing: each oscillator's Level sets how hard it
  drives the next one.

### Presets

- Click the preset's name in the top line to open the browser. A click on a preset loads it;
  the arrow keys and **<** **>** step through the list you see.
- Presets marked **Play** contain sequences: switch **Play** on or start the host.
- **Save as new** keeps the present sound with all settings, in the bank you type or choose.
- **Previous sound** brings back what you had before the last load.
- Your presets are in `Documents/Queen Elmyra Expanded/Presets`.

### Modulation page

- Drag from a source to a destination, or click one and then the other.
- Click a cable to edit it. Press Delete to remove it.
- With **Edit all voices** off, new cables reach only the selected voice.
- On any knob, right-click to connect a source.

### Sequencer page

- Click a light in the overview to switch a sequencer on, and a row to edit it.
- Sequencers run while the host plays (**Host**) or when **Play** is on.
- Choose a lane, then drag across the steps. The four rows below switch a step on, give
  it a note, accent it, or slide into it.
- **Value** goes to the patchbay as *Seq value* and can control anything there.

### Effects page

- Each voice has two slots. With **Edit all voices** on, all voices get the same effects.
- In the master rack, click a light to switch a module on, its name to edit it, and the
  arrows to move it.
- **Freeze** holds the sound while its Freeze control is above half.
- In the feedback matrix, drag a crossing up or down. Double-click for zero.
- For separate voice outputs, enable the plugin's extra outputs in the host and set the
  voice's chain to **Own output**.

### Voice page

- Switch **On** under *Voice drone* to reserve that voice for a drone. It sounds without keys.
- **Learn** stores the next chord that you play. **Import .scl** loads a Scala tuning.
- In **Split** mode, drag the ends of the bars above the keyboard to set the zones.
- **Generative** mode plays while the host plays or **Play** is on.

### Performance page

- Store one sound in **A** and one in **B**, then switch **Morph** on. **Recall** loads a side
  for editing and switches Morph off.
- **Everything** makes a new sound. The named buttons change only that part; **Lock** keeps it.
- **Undo** goes back to the sound before, and forward again.

### Wavetable editor

- **Edit** in oscillator A opens it. Choose a table under **Start from**, or import a WAV.
- Draw in the large window; hold Shift for a straight line. The bars below set harmonics.
- **Blend first to last** makes a smooth table from two different frames.
- **Use in oscillator A** plays the table. Edits are heard at once.

### MIDI Learn

- Switch **MIDI Learn** on (Performance page), touch any control on any page, then move a
  controller. Switch it off when finished.

## Licensing

JUCE 9 is available under AGPLv3 or a commercial license. Selling this plugin
closed-source needs the commercial one. "Queen Elmyra" is the name of a product
by Neutral Labs: get their permission or change `QEX_PRODUCT_NAME` in
`CMakeLists.txt` before a public release.
