# Gem80 Matrix Rain

A custom lighting effect for the **NuPhy Gem80** keyboard: green "digital rain" that reacts to your typing, built on top of NuPhy's QMK firmware. Comes with a browser simulator that runs the exact same algorithm, and a small script to tune everything over USB without reflashing.

[![Simulator screenshot: a Gem80 with green rain falling across the keys](docs/preview.png)](https://archangel-irk.github.io/gem80-keymap/)

**[Try the simulator in your browser →](https://archangel-irk.github.io/gem80-keymap/)**

## What it does

- **Rain across the keys.** Drops fall top to bottom with a pale head and a fading green tail. Idle, the rain is sparse; as you type it gets denser and faster, and every keypress spawns a drop from under the key you hit.
- **Glitches.** Now and then a random key flickers.
- **Caps Lock is the red pill.** The whole rain turns red while Caps Lock is on.
- **Light bar above Esc** breathes slowly when idle, brightens as you type and flashes on every keypress.
- **"gem" nameplate heats up** with your typing speed: dark green → bright green → white → red, then cools back down.
- **Tunable live.** Nine parameters (density, tail length, glitch rate, bar and nameplate modes, …) are stored in the keyboard and can be changed over USB at any time.
- Battery, connection and OS indicators on the light bar keep working as in stock firmware.

The stock "Digital Rain" effect lights whole keys white; this one was written to get what the name promises — green, in many shades.

## Try it without a keyboard

The [simulator](https://archangel-irk.github.io/gem80-keymap/) is a single HTML file ([docs/index.html](docs/index.html)). It is a line-by-line JavaScript port of the firmware code with the same integer arithmetic, and it is checked frame by frame against the C code (see [Tests](#tests)). Type on your own keyboard or tap the keys, drag the sliders, and it prints the two commands that apply the same settings to a real keyboard.

Add `?demo` to the URL to start with "Type for me" switched on, and `?lang=ru` for Russian.

## Tuning the real keyboard

`via.py` talks to the keyboard over VIA raw HID. It is plain Python with no dependencies (Windows only — it uses `ctypes` and the Win32 HID API). The keyboard has to be connected by cable.

```powershell
python -I -X utf8 via.py fx                        # show effect settings
python -I -X utf8 via.py fx density=160 head=200   # change on the fly
python -I -X utf8 via.py fx logo=5 save            # change and store in the keyboard
python -I -X utf8 via.py fx reset save             # back to defaults
python -I -X utf8 via.py rgb effect=43 hue=85 sat=255 bright=158 speed=128 save
```

Without `save` a change lasts until the keyboard is unplugged.

| Parameter | Default | Meaning (all 0–255) |
|---|---|---|
| `density` | 120 | how dense the rain is when idle |
| `boost` | 48 | how much typing speeds up and thickens the rain |
| `tail` | 236 | tail length (higher is longer) |
| `head` | 110 | head whiteness: 0 is the rain colour, 255 is pure white |
| `floor` | 0 | background glow of all keys |
| `glitch` | 64 | glitch rate, 0 turns glitches off |
| `react` | 20 | "activity" added per keypress — higher heats everything up faster |
| `bar` | 2 | light bar mode: 0 runner, 1 source, 2 pulse, 3 signal |
| `logo` | 4 | nameplate mode: 0 solid, 1 gradient, 2 flowing gradient, 3 typing-speed meter, 4 heat, 5 heat from dark |

Brightness, fall speed and colour are the keyboard's normal RGB settings, so the usual `Fn` shortcuts work too. The effect is number **43** in the effect list.

## Sleep fix

NuPhy's open source for the Gem80 is not the code their shipped firmware is built from, and its sleep handling is broken: when the keyboard goes to sleep (PC off or asleep, or 6 idle minutes on Bluetooth/2.4G) it cuts LED power and switches it back on 50 ms later, so the lights never go out. `Fn+]` (sleep on/off) only blinks and changes nothing. Any firmware built from that source has the bug, with or without the rain effect.

This build patches `sleep.c`:

- LEDs stay off while the keyboard sleeps and come back on the first keypress;
- on cable the keyboard also wakes by itself when the PC is powered on or woken by something else;
- `Fn+]` works again: it turns idle sleep off and on (sleep while the PC is off does not depend on it), as in the shipped firmware.

One difference from the shipped firmware remains: the MCU is not put into stop mode, it only powers the LEDs down and tells the radio module to sleep. On cable this does not matter; on battery an idle keyboard drains faster than with the official firmware.

`python -I -X utf8 via.py sleep` shows whether idle sleep is enabled, whether the LEDs are currently powered down and how long the keyboard has been idle.

## Building

The effect lives in [`fw/overlay/`](fw/overlay/keyboards/nuphy/gem80/ansi) and is applied on top of NuPhy's QMK fork ([`nuphy-src/qmk_firmware`](https://github.com/nuphy-src/qmk_firmware), branch `nuphy-keyboards`, tested at commit `f1856912`).

The helper scripts were written for one machine — Windows with WSL (Ubuntu), this repository at `D:\source\gem80-keymap` and the QMK tree in `~/gem80/qmk_firmware`. If your layout differs, change the paths at the top of the scripts.

```bash
# inside WSL
sudo apt install gcc-arm-none-eabi binutils-arm-none-eabi libnewlib-arm-none-eabi python3-venv dfu-util
bash fw/setup-src.sh        # clone NuPhy's fork with submodules
bash fw/setup-py.sh         # Python venv with QMK's requirements
python3 fw/make-overlay.py  # regenerate the patched copies of NuPhy's files
bash fw/test/run-tests.sh   # host tests
bash fw/build.sh matrix     # -> fw/out/gem80_matrix.bin
```

`make-overlay.py` patches five of NuPhy's files (`rules.mk`, `side.c`, `sleep.c`, `rgb_matrix_user.inc`, `keymap.c`) and refuses to run if any of its edits no longer matches exactly once, so it fails loudly when upstream changes. The full diff against NuPhy's tree is in [`fw/matrix-rain.patch`](fw/matrix-rain.patch).

A prebuilt image of the current version is in [`fw/out/gem80_matrix.bin`](fw/out/gem80_matrix.bin).

## Flashing

> [!WARNING]
> This is unofficial firmware, tested on exactly one keyboard: a Gem80 **tri-mode, ANSI** that shipped with firmware 2.1.5. Flash at your own risk. It is not for the wired-only or ISO versions.

NuPhy's firmware ignores VIA's "jump to bootloader" command, so the bootloader is entered with a key:

1. Save your keymap: `python -I -X utf8 via.py dump my-keymap.json`. Flashing a new build resets the VIA keymap to factory.
2. `python -I -X utf8 via.py bootkey` — temporarily maps `Fn+Esc` to "enter bootloader".
3. Start `bash fw/flash-wait.sh fw/out/gem80_matrix.bin` (Git Bash; expects `dfu-util.exe` from QMK Toolbox), then press `Fn+Esc`. The script waits for the STM32 bootloader and flashes.
4. Restore the keymap with `via.py restore my-keymap.json` and switch the effect on: `via.py rgb effect=43 hue=85 sat=255 save`.

To go back, flash NuPhy's official 2.1.5 image the same way — a copy is in [`fw/factory/`](fw/factory). If the keyboard does not respond at all, hold `Esc` while plugging in the cable to force the bootloader (this wipes the keyboard's settings).

## How it works

The Gem80 is an STM32F072 (128 KB flash, 16 KB RAM) with 88 LEDs under the keys, 5 in the light bar and 7 in the nameplate.

| File | Role |
|---|---|
| `matrix_rain.c/.h` | The rain itself: drops, tails, glitches and the typing "activity" level. Portable integer-only C with no QMK dependencies. Runs on a 6×17 grid at 20 ms ticks and maps the grid to LEDs. |
| `matrix_rain_side.c/.h` | Light bar and nameplate modes. Also portable C. |
| `matrix_rain_qmk.c` | Glue: rendering, Caps Lock, and the VIA custom-value handler that exposes the parameters and stores them in EEPROM. |
| `keymaps/via/config.h` | Reserves 10 bytes of VIA custom config for the settings. |

Because the core has no QMK dependencies, the same files compile on a PC for testing and were ported to JavaScript for the simulator.

### Tests

- `fw/test/run-tests.sh` builds the core with `-Wall -Wextra -Wconversion -Werror` under AddressSanitizer and UBSan, soaks it for hundreds of thousands of ticks with edge-case and garbage inputs, and writes reference traces: a checksum of every output for each of 3000 frames.
- The same script compiles the patched `sleep.c` against small stubs of the QMK environment ([`fw/test/sleep/`](fw/test/sleep)) and plays scenarios through it — cable with the PC on, PC switched off and on again, Bluetooth with and without a link, sleep disabled — checking when the LEDs are powered.
- `fw/test/check-sim.py` runs the simulator page in headless Edge and compares its traces with the C ones frame by frame.

## The keymap part

`via.py` started as a keymap tool: `dump` and `restore` save and load all eight VIA layers. `via.py apply` writes **my personal top row** for Windows (HDR toggle on F1, media keys on F7–F12, and so on) — read `plan()` in the script before running it on your keyboard. The HID device path at the top of the script is specific to my machine and USB port; replace it with your keyboard's `MI_01` interface path.

## Notes

- Code comments and the agent notes in `CLAUDE.md` are in Russian.
- Not affiliated with NuPhy. `fw/ref/` holds reference copies of NuPhy's sources, and `fw/factory/` their official firmware image.
- Designed and written together with [Claude Code](https://claude.com/claude-code).

## License

GPL-2.0-or-later, like QMK and NuPhy's fork that this builds on. See [LICENSE](LICENSE).
