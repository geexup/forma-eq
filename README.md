<div align="center">
  <img src="Docs/icon.png" width="100" alt="Forma EQ icon">
  <h1>Forma EQ</h1>
  <p><strong>A system-wide equalizer for macOS with room correction and a live spectrum</strong></p>
  <p>English &nbsp;·&nbsp; <a href="README.ru.md">Русский</a></p>
  <p><a href="#install">Install</a> &nbsp;·&nbsp; <a href="#listen">Listen</a> &nbsp;·&nbsp; <a href="#menu-bar-controls">Menu bar</a> &nbsp;·&nbsp; <a href="#measure">Measure your room</a> &nbsp;·&nbsp; <a href="#presets">Customize presets</a></p>
  <img src="Docs/en/spectrum.png" width="100%" alt="Forma EQ showing the input and output spectra, a room correction at 60 percent and two Punch filters">
</div>

Play a familiar track and switch between **Original** and **Equalizer**. Drag a point on the amber curve to hear how a small change affects the mix. If the bass booms where you sit, measure the response there and adjust the correction independently of your preset.

| Live microphone overlay | Frequency response |
| :---: | :---: |
| [![Pink microphone trace and Club controls](Docs/en/microphone.png)](Docs/en/microphone.png) | [![Measured response, correction preview and peak Club response](Docs/en/response.png)](Docs/en/response.png) |
| The pink line shows what the microphone picks up. | Purple shows the measurement. Blue previews the correction. |

<sub>All screenshots use a synthetic signal and a simulated room. Click either plot to enlarge it.</sub>

<a id="install"></a>
## Install

Requires macOS 14.2 or later and Apple developer tools with a recent macOS SDK. Run `xcode-select --install` if needed.

```sh
git clone https://github.com/geexup/forma-eq.git
cd forma-eq
make install
open "$HOME/Applications/Forma EQ.app"
```

The build uses Apple frameworks and installs an ad hoc signed app in `~/Applications`. To update, quit Forma EQ, run `git pull --ff-only` and repeat `make install`.

<a id="listen"></a>
## Listen

1. **Check the devices.** Both rows follow macOS by default. The speaker menu changes the output for the whole Mac. The microphone menu selects an input just for Forma EQ. Selecting one leaves monitoring off.
2. **Click ⏻** and allow system audio access when macOS asks. Teal means connected. Start playback and switch between **Original** and **Equalizer**. Click ⏻ again to disconnect and return to direct playback.
3. **Click the microphone icon** to overlay the live room spectrum. The icon turns pink while active. **Align curves** shifts the display using the midrange level. It leaves playback unchanged. Minimizing the window stops the microphone.

Use a stereo output at 44.1–96 kHz. If the output or sample rate changes, check the volume and reconnect. The latest room measurement is shared across outputs. Turn correction off when switching to headphones or a different speaker setup.

<a id="menu-bar-controls"></a>
## Menu bar

<a href="Docs/en/menu-bar.png"><img src="Docs/en/menu-bar.png" width="660" alt="Slashed bars mean off. Even bars mean original audio. Uneven bars mean the equalizer is selected."></a>

Click the Forma EQ icon in the macOS menu bar to connect or disconnect, compare **Original** and **Equalizer**, toggle **Room correction** or **Club**, or select a preset. Checkmarks show your current settings. You can choose a preset while disconnected and click **Turn Forma EQ on** when you want to listen.

Closing the main window keeps Forma EQ running in the menu bar. Hiding or minimizing the window stops the microphone and any ongoing sweep. Choose **Show Forma EQ** or click the Dock icon to bring the window back. **Quit Forma EQ** (⌘Q) disconnects the audio and exits.

<a id="measure"></a>
## Measure your room

1. Pause music. Place the selected microphone at ear height at your listening position.
2. Click **Measure response**, check the devices and start at a quiet level. Two sweeps take about 16 seconds and bypass the equalizer. Press **Esc** to stop and keep the previous measurement.
3. Open **Response plot** to compare the measurement with a prediction. After a successful measurement, turn on **Room correction** and adjust **Amount**. To hear the correction alone, select **No preset** and switch **Club** off.
4. For a fair comparison, try switching correction on and off at similar listening levels. The equalizer reserves headroom for boosted frequencies.

### How many filters?

Open the gear menu or press **⌘,**. The app checks 45 frequency bands in two sweeps. For each accepted band the sweeps differ by less than 3 dB and both readings are at least 12 dB above the noise. The count describes how much of the measurement passed these checks.

| Correction filters | When to try them |
| --- | --- |
| **6 · Broad** | Smooth broad peaks with fewer filters. |
| **12 · Standard** | Start here. This is the default. |
| **18 · Detailed** | Follow smaller variations. Compare from a second seat before keeping the result. |

Changing the filter count reuses the saved measurement. **Interface language** follows macOS by default. Choose English or Russian and reopen the app to change it.

<img src="Docs/en/settings.png" width="490" alt="Settings showing the three filter options, measurement checks and language selector">

The response includes the speakers, room and microphone. Relative levels use the median from 300 to 2500 Hz. Individual microphone calibration files are currently unsupported. The calculated curves are predictions. The built-in sweep always bypasses the filters, so use an independent measurement to verify the processed sound.

<a id="presets"></a>
## Customize presets

- Click **+** beside the presets to start from scratch or copy the current bands. **More** holds the presets that do not fit. The selected one stays visible.
- Double-click the live spectrum or click **+** under **Bands** to add up to six parametric filters. Drag a point to change frequency and gain. Higher **Q** narrows the band.
- **Remove band** deletes one point. **Reset preset** restores the starting bands. Right-click a preset or use **•••** to rename or delete it. The same menu can restore deleted factory presets.
- **Club** adds a narrow bass boost independently of the preset. The sliders set frequency (50–85 Hz), gain (up to 4 dB) and width. **Transients only** lets the boost fade on sustained notes. Click **ⓘ** for details.

## Privacy and development

Audio stays in memory on the Mac. Forma EQ stores preferences, the selected input identifier and numerical results from the latest measurement locally. It installs no audio driver and sends no audio over the network.

AppKit and Objective-C++ handle the interface. A Core Audio process tap captures system playback. The microphone has a separate input queue. C++17 and Accelerate handle filtering, spectral analysis and room measurement.

```sh
make          # Build the app in build/
make test     # Run DSP tests and validate app resources
make preview  # Test presets and UI, render build/en and build/ru without audio
```
