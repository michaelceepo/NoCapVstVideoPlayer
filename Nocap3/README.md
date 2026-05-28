# NoCap2

`NoCap2` is a Windows-first JUCE + FFmpeg VST3 plugin that loads MP4 video, plays the MP4 audio, and displays the frame matching the host DAW timeline position. The DAW transport is the master clock. There is no artificial 30-second cap or demo limit.

## Features

- VST3 plugin for REAPER and other VST3-capable DAWs
- MP4 loading through FFmpeg
- MP4 audio playback synced to the host transport
- Video frame display inside the plugin editor
- DAW timeline driven sync, including while stopped
- Video offset control
- Start timecode control
- Frame rate and SMPTE display
- Drag-and-drop MP4 loading
- Aspect ratio lock toggle
- Collapsible bottom status panel
- Playhead polling stored in atomics only on the audio thread
- Session state persistence for the last loaded video path

## Project Layout

```text
NoCap2/
  CMakeLists.txt
  README.md
  Source/
    PluginProcessor.h
    PluginProcessor.cpp
    PluginEditor.h
    PluginEditor.cpp
    VideoDecoder.h
    VideoDecoder.cpp
    VideoFrame.h
    TransportSync.h
    TransportSync.cpp
```

## Requirements

1. Windows 10 or 11, 64-bit
2. Visual Studio 2022 Community
3. Visual Studio workload: `Desktop development with C++`
4. CMake 3.22 or newer
5. FFmpeg development build with headers, libs, and DLLs
6. JUCE:
   - default path: fetched automatically by CMake with `FetchContent`
   - optional alternative: install JUCE separately and configure with `-DNOCAPVIDEOVST_FETCH_JUCE=OFF`

## FFmpeg Layout

The default CMake setup expects FFmpeg at:

```text
C:/ffmpeg
  include/
  lib/
  bin/
```

If your FFmpeg lives elsewhere, point CMake at it with `-DFFMPEG_ROOT=...`.

## Build Instructions

1. Install Visual Studio 2022 Community with `Desktop development with C++`.
2. Install CMake and make sure `cmake` is on your `PATH`.
3. Download an FFmpeg dev build that includes `avcodec`, `avformat`, `avutil`, and `swscale`.
4. Place FFmpeg at `C:/ffmpeg`, or choose a different path and pass it with `-DFFMPEG_ROOT=...`.
5. Open a terminal in the `NoCapVideoVST` folder.
6. Configure:

```powershell
cmake -B build -S . -G "Visual Studio 17 2022" -A x64 -DFFMPEG_ROOT=C:/ffmpeg
```

7. Build:

```powershell
cmake --build build --config Release
```

8. Copy the built plugin bundle to the VST3 folder:

```text
C:/Program Files/Common Files/VST3
```

9. Make sure the FFmpeg runtime DLLs are available. The easiest option is to copy the needed DLLs from `C:/ffmpeg/bin` next to the plugin contents or somewhere on your system `PATH`.
10. Open REAPER.
11. Rescan VST3 plugins.
12. Add `NoCap2` to a track.
13. Click `Load MP4`, choose a file, move or play the REAPER timeline, and confirm the video follows the playhead.

## Exact Build Commands

Run these from `C:\Users\Mike\Desktop\NoCap2`:

```powershell
cmake -B build -S . -G "Visual Studio 17 2022" -A x64 -DFFMPEG_ROOT=C:/ffmpeg
cmake --build build --config Release
```

## Exact Install Path

Install the built bundle to:

```text
C:/Program Files/Common Files/VST3/NoCap2.vst3
```

The built bundle is typically generated at a path similar to:

```text
NoCap2/build/NoCap2_artefacts/Release/VST3/NoCap2.vst3
```

## Troubleshooting

### Plugin not found

- Confirm you built the `Release` configuration.
- Confirm the `.vst3` bundle is inside `C:/Program Files/Common Files/VST3`.
- Force a VST3 rescan in REAPER.
- Make sure you built `x64`, not `Win32`.

### FFmpeg DLL missing

- If the plugin loads in the DAW but fails immediately, missing FFmpeg DLLs are a common cause.
- Copy the required DLLs from `C:/ffmpeg/bin` so Windows can find them.
- Keep architecture consistent: 64-bit DAW, 64-bit plugin, 64-bit FFmpeg DLLs.

### MP4 not loading

- Confirm the file is a readable local `.mp4`.
- Try another H.264 MP4 file first.
- Check the plugin's `decoder status` text for the reported error.

### Black screen

- Move the DAW playhead to a visible point in the video.
- Confirm the DAW is reporting timeline information to the plugin.
- Check whether the decoder status reports `Ready` or an error.
- Some unusual files may decode but not produce a frame immediately after a seek; moving the playhead a little can help confirm that decoding is active.

### REAPER not scanning

- Verify REAPER is looking at the standard VST3 path.
- Make sure the `.vst3` bundle was copied completely.
- Restart REAPER after copying the plugin.

### Architecture mismatch x64

- Build with `-A x64`.
- Use 64-bit Visual Studio tools.
- Use 64-bit FFmpeg libraries and DLLs.

## Known Limitations

- Audio playback follows the host transport and currently assumes the decoded MP4 should be rendered as stereo.
- Very large timeline jumps cause a seek, which can be slower than continuous forward playback.
- Frame-accurate sync depends on host playhead reporting frequency and the source file's keyframe structure.
- The decoder currently assumes one primary video stream and does not expose stream selection controls.
- Runtime FFmpeg DLL deployment is still manual.

## Implemented Upgrades

1. Offset control
2. Start timecode control
3. Frame rate display
4. SMPTE timecode
6. Drag-and-drop MP4 loading

## Remaining Upgrade Ideas

5. Separate video window
7. Audio extraction and mute option
8. Marker and cue display
