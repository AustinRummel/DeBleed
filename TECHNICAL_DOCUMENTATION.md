# DeBleed Technical Documentation

## Chapter 1: System Overview

DeBleed is a JUCE-based C++ desktop application that removes bleed from drum multi-track recordings. The program accepts multiple WAV files, assigns semantic drum roles per track, performs multi-threaded analysis, and then applies configurable debleed DSP in parallel rendering workers.

### Core flow

1. UI collects tracks and settings.
2. Track metadata is validated (including duplicate enabled type checks).
3. Analysis runs per enabled track and stores updated parameters.
4. Processing runs per track and writes output WAV files.
5. Status/progress is reported back to the GUI thread.

### Main modules

- UI orchestration: [JuceMainComponent.cpp](JuceMainComponent.cpp), [JuceMainComponent.h](JuceMainComponent.h)
- Window/bootstrap: [JuceMain.cpp](JuceMain.cpp)
- DSP engine and methods: [DeBleedProcessor.cpp](DeBleedProcessor.cpp), [DeBleedProcessor.h](DeBleedProcessor.h)
- WAV I/O: [WavFile.cpp](WavFile.cpp), [WavFile.h](WavFile.h)
- Playback: [AudioPlayer.cpp](AudioPlayer.cpp), [AudioPlayer.h](AudioPlayer.h)

---

## Chapter 2: Application Architecture

The app uses a controller-style main component (`DeBleedMainComponent`) that owns UI controls, track state, worker-thread coordination flags, and progress model values.

### Key architecture decisions

- **Single owner of session state** in the main component (`tracks`, output directory, master tweak values).
- **Background worker threads** for analysis and processing.
- **UI updates marshaled to message thread** via `juce::MessageManager::callAsync`.
- **Track-level parallelism** for throughput.

### Data shape (conceptual)

Each track entry stores:

- Source file path
- Selected track type label
- Enable/disable debleed flag
- Analysis-computed parameters
- Analysis completion state

---

## Chapter 3: UI and Interaction Model

The main window is a custom JUCE component with:

- Global method toggles
- Track row list (type, enable state, tweak/remove actions)
- Master tweak section
- Analyze/process progress bars
- Status line

### Track-row behavior

- Rows are generated from the `tracks` vector on every refresh.
- Dropdown options are rebuilt from `Tom Count` and fixed role list.
- Overhead/room tracks default to debleed disabled.

### Drag/drop and file add behavior

- `.wav` files are accepted.
- File names are parsed to infer track types automatically.
- Generic tom naming is incremented across newly added toms.
- Output path auto-sets to `<track folder>/DeBled`.

---

## Chapter 4: Analysis Pipeline Internals

`runAnalyzeAll()` executes analysis with these phases:

1. Concurrency guard (`workerRunning` atomic exchange).
2. Session validation (non-empty tracks, duplicate enabled type prevention).
3. Candidate index collection (`shouldDebleed` tracks only).
4. Reference discovery (kick and one overhead path if present).
5. Per-track worker execution:
   - Load audio
   - Apply global toggles + master tweaks
   - Load references when applicable
   - Run processor analysis
   - Store returned parameters + mark analyzed
6. Completion callback on UI thread:
   - Auto-select method toggles for best-fit session
   - Update status and refresh rows

### Thread-safety notes

- Shared `tracks` access guarded by mutex.
- Progress counters updated atomically/simple scalar update pattern.
- UI components updated only on message thread.

---

## Chapter 5: Processing Pipeline Internals

`runProcessAll()` follows a similar pattern with output rendering:

1. Concurrency guard.
2. Validation (tracks exist, output path, analysis complete for enabled tracks).
3. Reference discovery.
4. Per-track processing worker:
   - Load source audio
   - Apply bypass for disabled rows
   - Apply toggles and master tweaks
   - Load references when enabled
   - Run processing
   - Save output in auto output directory
5. Completion callback updates status/progress visibility.

### Output naming

- Enabled row: `<stem>_debleeded.wav`
- Disabled row: `<stem>_passthrough.wav`

---

## Chapter 6: DSP Method Composition

DeBleed supports stacked processing methods controlled by toggles:

- Dynamic debleed (envelope/gating style behavior)
- Spectral suppression helpers
- Reference-informed suppression (kick/overheads)
- AI-assisted mask estimation
- Adaptive floor suppression
- Optional external Demucs bridge

### Parameter application order

- Start with per-track defaults/last analyzed values.
- Apply global method enable/disable state.
- Apply master tweak offsets/scaling.
- Pass final parameters into processor for analysis/processing.

---

## Chapter 7: Filename Inference Engine

Type inference maps file name tokens to track roles.

### Pattern groups

- Kick: `kick`, `bd`, `bass drum`
- Snare: `snare`, `sd`
- Hi-Hat: `hihat`, `hi-hat`, `hh`
- Overheads: `overhead`, `oh`
- Rooms: `room`, `rm`
- Toms: explicit `tom N` or generic `tom/rack/floor`

### Channel side inference

L/R assignment is derived from common markers (`_L`, `_R`, `left`, `right`, etc.) for overhead and room tracks.

### Tom indexing behavior

- Explicit `tom N` keeps `N` if available in choices.
- Generic tom names consume next tom slot (`Tom 1`, `Tom 2`, ...), wrapping within configured tom count.

---

## Chapter 8: Output Directory Policy

Output directory is intentionally constrained:

- Always set to `DeBled` under the selected track directory.
- UI output button acts as informational re-application of the same rule.
- Directory is created during processing if missing.

This ensures predictable output placement and removes manual path mismatch errors.

---

## Chapter 9: Build, Packaging, and Runtime Layout

### Build path

- Configure: `cmake -S . -B build -G "Visual Studio 17 2022" -A x64`
- Build: `cmake --build build --config Release`

### Runtime binaries

- Primary build artifact: [build/bin/Release/DeBleed.exe](build/bin/Release/DeBleed.exe)
- Distribution copy: [Program/DeBleed.exe](Program/DeBleed.exe)

### Assets

- Logo: [assets/images/Logo.png](assets/images/Logo.png)
- Font: [assets/fonts/Montserrat-Bold.ttf](assets/fonts/Montserrat-Bold.ttf)

---

## Chapter 10: Extensibility and Maintenance Notes

### Recommended extension points

- Add new filename heuristics in inference helper functions.
- Add new method toggles in `applyGlobalMethodToggles` and UI setup.
- Add per-track metadata fields in the track entry structure and row UI.

### Common maintenance risks

- Updating shared track state outside mutex-protected sections.
- UI mutation from background threads.
- Introducing new track labels without updating duplicate-validation rules and defaults.

### Suggested validation checklist for future changes

1. Add several mixed drum filenames and verify inferred roles.
2. Confirm duplicate detection for enabled rows.
3. Analyze then process and verify progress/status transitions.
4. Confirm output written to `DeBled` under source folder.
