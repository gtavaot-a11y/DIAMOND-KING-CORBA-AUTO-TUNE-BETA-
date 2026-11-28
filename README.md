# DIAMOND KING CORBA: AUTO TUNE

Real-time vocal pitch correction (VST3; AU on Mac). This is source code: build it once to get the plugin.

## Build on GitHub
1. Create a **new** repository (separate from other plugins).
2. Upload everything in this folder, keeping the `Source` and `Tests` folders. `CMakeLists.txt` must be at the top.
3. If `.github/workflows/build.yml` did not upload, use **Add file > Create new file**, type that path, paste its contents, commit.
4. **Actions** tab > **Build plugin**. When it finishes, download your system's file under **Artifacts**.
5. Windows: copy the `Diamond King Corba Auto Tune.vst3` folder from `VST3` to `C:\Program Files\Common Files\VST3`.
6. FL Studio: **Options > Manage plugins > Find installed plugins**.

Or build locally with `build_windows.bat` / `sh build_mac.sh`.

## Using it
1. Put it **first** on the vocal's mixer track.
2. Set **KEY** and **SCALE** to match the beat. A wrong key is the most common reason it sounds off.
3. Pick a preset. **Melodic Hard** is the fast, obvious tuned sound.
4. Feed it a dry, single voice. Harmonies, backing music or room echo confuse pitch tracking.

| Control | What it does |
|---|---|
| Retune | 0 ms snaps instantly; higher is more natural |
| Humanize | Relaxes tuning on held notes |
| Amount | How far notes are pulled to pitch |
| Transpose / Formant | Moves pitch / changes voice character |
| Punch / Air | Compression / brightness |
| Echo / Reverb | Tempo-synced echo / space |
| Mix | Dry against processed |
| Voice | Low, Normal, or High with lower latency |

Latency is about 39 ms (Low), 30 ms (Normal) or 21 ms (High). The DAW compensates on playback; when
monitoring your own voice while recording you may hear the delay, so try **High / Low Latency** if your voice suits it.

## Licence note
Built with JUCE (AGPLv3 or JUCE licence, see https://juce.com). "Auto-Tune" is a registered trademark of
Antares, so get advice on the product name before selling it.
