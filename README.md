# DeBleed User Manual

DeBleed is a desktop app for cleaning drum mic bleed in multi-track WAV sessions.

## 1) What DeBleed Does

- Loads multiple drum tracks and assigns a drum role per file.
- Analyzes each enabled track and prepares optimized processing parameters.
- Processes tracks in parallel and writes cleaned output files.
- Supports combined methods: Dynamic, Spectral, Reference, AI Assist, Adaptive Floor, and optional External Demucs.

## 2) Quick Start

1. Launch [Program/DeBleed.exe](Program/DeBleed.exe).
2. Set `Tom Count`.
3. Click `Add Track(s)...` and select your WAV files.
4. Review auto-selected track types in each row.
5. Confirm `Debleed` toggles for tracks you want processed.
6. Click `Analyze`.
7. Click `Process`.

Output is always auto-set to a `DeBled` folder in the selected track directory.

## 3) Main Window Guide

- **Top actions**
  - `Add Track(s)...`: adds one or more WAV files.
  - `Clear`: removes all loaded tracks.
  - `Output Folder...`: informational in current behavior (output is automatic).
  - `Analyze`: analyzes enabled tracks.
  - `Process`: renders all tracks.

- **Method toggles**
  - `Dynamic`, `Spectral`, `Reference`, `AI Assist`, `Adaptive Floor`, `External Demucs`.
  - These methods can be combined.

- **Track rows**
  - File name label.
  - Track type dropdown.
  - `Debleed` toggle.
  - `T` button for per-track tweak dialog.
  - `Remove` button.

- **Progress and status**
  - Separate analyze and process bars.
  - Status line reports current operation and outcomes.

## 4) Track Type Assignment

- DeBleed attempts to auto-assign type from filename tokens:
  - Kick (`kick`, `bd`, `bass drum`)
  - Snare (`snare`, `sd`)
  - Hi-Hat (`hihat`, `hi-hat`, `hh`)
  - Overheads and Rooms with L/R detection
  - Toms (`tom`, `rack`, `floor`, `tom N`)
- Generic tom files are auto-incremented (`Tom 1`, `Tom 2`, ...).
- You can still manually change any dropdown.

## 5) Analyze Workflow

- Validates no duplicate enabled track types.
- Runs multi-threaded analysis for enabled tracks.
- Updates per-track parameters from analyzer results.
- Auto-selects best method toggles **after analysis completes**.

## 6) Process Workflow

- Requires tracks and a valid auto output path.
- Requires enabled tracks to have completed analysis.
- Processes in parallel and writes:
  - `_debleeded.wav` for enabled tracks
  - `_passthrough.wav` for disabled tracks

## 7) Output Folder Behavior

- Output path is automatically set to:
  - `<selected-track-directory>/DeBled`
- The app creates the folder during processing if needed.

## 8) Tweak Controls (Per Track)

- `Debleed Amount`
- `Threshold (dB)`
- `Range (dB)`
- `Release`
- `Hold`
- `Lookahead`
- `AI Strength`
- `Adaptive Floor Strength`

Use `T` on a row to open the tweak dialog and apply values for that track.

## 9) Build and Run

### Windows (CMake)

```bash
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

If you use `build.bat`, it can auto-install missing dependencies and Demucs. For that automatic setup path, these are required:

- `winget` available on the machine
- Internet access
- Sufficient permissions to install software (admin/elevated permissions may be required)

Binary output:
- [build/bin/Release/DeBleed.exe](build/bin/Release/DeBleed.exe)

Deployment copy used in this repo:
- [Program/DeBleed.exe](Program/DeBleed.exe)

## 10) Troubleshooting

- **Analyze says duplicate track type**
  - Ensure no two enabled tracks use the same dropdown type.
- **Process says tracks are not analyzed**
  - Run `Analyze` first.
- **No output generated**
  - Check status line for errors and confirm source files still exist.

## Technical Documentation

For internal architecture and implementation details, see:
- [TECHNICAL_DOCUMENTATION.md](TECHNICAL_DOCUMENTATION.md)
