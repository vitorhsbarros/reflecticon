# VT Reverb DN780

This fork adds **VT Reverb DN780**: the DN780 emulation below as its own plugin (AU, VST3 and
standalone app), with the unit's silver front panel under a VT Reverb style rail.

<img width="1000" alt="VT Reverb DN780" src="docs/vt-reverb-dn780.png" />

- **LOAD FIRMWARE**: choose your v2.2 EPROM image (32 KB), or drop it on the window. No firmware is
  included; the path is remembered.
- **PROGRAMS** folds the program list in and out; click a program to load it.
- **MIX** (the red knob on the rail): dry against the effect; double-click for 100 % wet.
- **POWER** (the red button by the keypad) bypasses the plugin: lit = on, dark = the dry signal
  (latency-aligned, crossfaded). It is also the host's bypass.
- **Type a value**: click a readout (predelay, pattern, level, decay, LF, HF, room size, memory),
  type a number and press Return. The plugin presses the parameter key and steps UP / DOWN on the
  unit's own firmware until the display shows it (or the nearest value the firmware allows).
- The editor opens on the hardware panel; its keys, displays and LEDs are the firmware's own.
  **Easy controls** switches to plain sliders.

macOS builds: the **DN780 macOS** workflow (`.github/workflows/dn780-macos.yml`) runs on every push
to `dn780-macos` and keeps `VTReverbDN780-…-macOS.zip` as the run's artifact. Unzip it, run
`macsetup_remove_quarantine.command`, then copy the `.component` to `~/Library/Audio/Plug-Ins/Components/`
and the `.vst3` to `~/Library/Audio/Plug-Ins/VST3/`.

## VT Reverb RMX16 and VT Delay DMX 15-80S

The fork's RMX16 and DMX 15-80S emulations as VT plugins (AU, VST3 and standalone app), with a VTS
maker's plate and the same rail (LOAD FIRMWARE, PROGRAMS, MIX, Easy controls).

<img width="1000" alt="VT Reverb RMX16" src="docs/vt-reverb-rmx16.png" />
<img width="1000" alt="VT Delay DMX 15-80S" src="docs/vt-delay-dmx1580s.png" />

- **LOAD FIRMWARE**: choose the ROM files or their folder. RMX16: v3.2 boot ROM R316 and IC1-IC4.
  DMX 15-80S: DMX23-3 and DMX-10-SHL-406-1/2/3. No firmware is included.
- **Power on/off**: off bypasses the plugin (the dry signal, latency-aligned, crossfaded) and darkens
  the panel; on boots the RMX16's firmware again. Saved with the session.
- The DMX's ch a norm / lock in switch is the firmware's lock-in; ch b's is drawn only. Chan. a in
  phase is in Easy controls.

macOS builds: the **AMS macOS** workflow (`.github/workflows/ams-macos.yml`) runs on every push to
`dn780-macos` and keeps `VTReverbRMX16-…-macOS.zip` and `VTDelayDMX1580S-…-macOS.zip` as the run's
artifacts. Install them as the DN780 above.

---

# reflecticon

This started as an emulation of one reverb machine from the service manual schematics: the 1978 Lexicon 224 (and 224x and 224xl).

I've since added four more early reverbs and delay units:
* AMS RMX16
* AMS DMX 15-80s
* Klark Teknik DN780
* Ursa Major StarGate 323

The Lexicon 224 has a web demo (you still need to supply the ROMs): https://joelanders.github.io/reflecticon/

* Makers and model names are named only to say what is emulated. This project is not affiliated with
or endorsed by any of them or their owners.

The Lexicon 224 is still the most interesting to me.

[Biography of the machine's designer](https://www.davidgriesinger.com/biographies/) (with photo of him prototyping on the bench!).

I'm still not sure what's more impressive: designing the reverb *algorithms* that sound good ~50 years later (presumably initially without realtime rendering hardware) or
designing and building the *machine* that runs the algorithms. 1975-1978 predates DSP chips by a few years, so David Griesinger built a
programmable DSP out of a few boards of 7400 series TTL logic chips. An 8080 host computer writes ~100 32-bit instructions to a shared
Writable Control Store, and these run in a straight line once per audio frame. Throughput is one Delay Memory access and one MAC per instruction.

The web demo:

<img width="750" alt="The web page" src="https://github.com/user-attachments/assets/c0db1bfa-9a64-4a50-8ab3-c72e130a686f" />

The plugin:

<img width="560" alt="The plugin" src="https://github.com/user-attachments/assets/230c2c7c-5f06-43e8-8b63-90de70f8466e" />

## Layout

```
224/
  8080                 I made an 8080 emulator with https://github.com/floooh/chips
  sbc                  The board with the 8080 on it
  emulator             All the boards brought together
  juce-plugin          JUCE plugin
  analog               SPICE simulations of analog parts
  gate-level-verilog   1:1 with the chips on the schematics
  board-level-verilog  Higher abstraction level
  isa-level-verilog    Highest abstraction level
  isa-level-cpp        The fast version
  schematics
  web-demo
rmx16/  dmx1580/  dn780/  sg323/
  core/         the emulator
  plugin/       the plugin's machine definition and front panel
  tests/        check_machine: the machine against its ROMs
shared/         code the machines above share: the plugin framework (JUCE), ROM recognition,
                threading, the hardware-panel API, host checks
web/            one web page for rmx16, dmx1580, dn780 and sg323
notes/          notes that span machines
```


## Building

The 224: `make help` in `224/` lists the targets. Your ROMs go in `224/firmware/`.

The others, from this folder (JUCE 8 is fetched unless you point at a copy):

```
cmake -S . -B build -G Ninja [-DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE]
cmake --build build
build/rmx16/rmx16_check_machine <folder with your RMX16 ROMs>
sh web/build.sh && python3 -m http.server -d web/page 8323
```

See [`shared/README.md`](shared/README.md) and [`web/README.md`](web/README.md).

## License

AGPL-3.0. Third-party code keeps its own licence (see the `LICENSE-*` files beside it).
