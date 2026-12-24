# StageForge — Windows VST3

This repository builds a 64-bit Windows VST3 guitar amp plugin using GitHub Actions.
You do **not** need to install JUCE, Visual Studio, or CMake locally. The GitHub runner
downloads JUCE and builds the plugin.

## Build it

1. Create a new GitHub repository (for example `StageForge`).
2. Upload the complete contents of this folder, including the hidden `.github` folder.
3. Open the repository's **Actions** tab.
4. Select **Build Windows VST3** and click **Run workflow** (or push to `main`).
5. When the run finishes, open it and download **StageForge-Windows-VST3** under Artifacts.
6. Extract the artifact. Copy `StageForge.vst3` into:
   `C:\Program Files\Common Files\VST3`
7. Rescan plugins in your DAW.

## Current prototype scope

- Three amp voicings: Lead, Crunch, Clean
- Gain, Bass, Middle, Treble, Presence, Master
- Gate, overdrive, delay, chorus, reverb
- Cabinet voicing control
- Starter presets: Paradigm, The Stage, Angels, Cosmic Clean
- Plugin parameter state saving

**Important:** this is a first functional DSP prototype, not a finished commercial-grade
amp model. The cabinet control is currently a speaker/cabinet voicing approximation,
not a convolution IR loader. The presets are original starting points inspired by
broad tonal characteristics, not official Avenged Sevenfold presets or exact reproductions.
It must be auditioned and tuned with a real guitar/interface/DAW before judging its sound.

## If the build fails

Open the failed GitHub Actions run and copy the first actual compiler/CMake error.
Do not send only the final "process completed with exit code 1" line.
