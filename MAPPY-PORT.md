# Arcade Mappy on the 4-inch CYD

This is an opt-in four-game prototype on the local `mappy-prototype` branch, based on the known-good Galagino v2.3.3. The regular checkout and build do not require Mappy headers. Never publish generated game headers, the original ZIP, or a firmware binary containing these ROMs.

## Local build

From the worktree, use Python 3 and Arduino CLI with ESP32 Arduino core 2.0.9:

    py romconv/mappy/mappy_rom_convert.py "$HOME/mame/roms/mappy.zip" galagino
    arduino-cli compile --fqbn esp32:esp32:esp32:PartitionScheme=huge_app --build-property "compiler.c.extra_flags=-DE32R40T_CONF -DE32R40T_MAPPY" --build-property "compiler.cpp.extra_flags=-DE32R40T_CONF -DE32R40T_MAPPY" --output-dir "<local private output dir>" galagino

Reuse your existing locally generated Galaga/Pac-Man/Dig Dug headers in the worktree. Without the E32R40T_MAPPY build flag there are only the three original games. In the four-game build, the launcher has four color marquees. Select Mappy, use START to add a credit and start, hold or slide left/right in the game field, and use DOOR or a short upward flick while steering. Mappy uses its native upright 224×288 layout and the existing Fit Width/Pixel Perfect setting and volume. The original self-test remains visible.

MAME validates David's Mappy (US) ZIP as best available. The two same-name 58xx warnings refer to each undumped custom MCU, not the CPU programs or the sound PROM. Use the dumped local set unmodified; the port handles its custom I/O in software. Installed MAME and prototype both accepted the same scripted coin/start/left/right sequence and produced matching intro and first-mansion screens. RGB565 rounds colors differently and the port does not imply clock/analog accuracy. Host regression covers the intro fingerprint, renderer write boundaries, controller and generated sound registers. Actual CYD sound and play still need to be confirmed.

## Attribution

The Mappy driver, lightweight 6809 core, Mappy marquee, ROM conversion, and 15xx sound register handling are adapted from galagino/galagino custom commit 518c9b1a154a0abd49fdc22d9b57e201ddedca4b. License text: MAPPY-PORT-COPYING (GPL-3.0). The custom-I/O behavior ultimately follows MAME src/mame/namco/namcoio.cpp (BSD-3-Clause, Nicola Salmoria). No CPU program, sound PROM, or graphics ROM was downloaded from that fork. The converter verifies checksums of the files from the user's own MAME ZIP and leaves generated data ignored.

MAME links:
- https://github.com/mamedev/mame/blob/master/src/mame/namco/mappy.cpp
- https://github.com/mamedev/mame/blob/master/src/mame/namco/namcoio.cpp
- https://github.com/galagino/galagino/tree/518c9b1a154a0abd49fdc22d9b57e201ddedca4b
