# 4-inch CYD gameplay timing

This change is limited to the 4-inch E32R40T build and does not patch the ROMs or hide their self-tests.

- v2.1 baseline on the 4-inch CYD: Fit Width drew 16.2–16.4 frames/s over ten reporting intervals. It notified the emulator twice per display frame, limiting gameplay to at most roughly 32–33 emulated frames/s during that run. Native menu FPS was not a gameplay benchmark.
- v2.2: CPU emulation has an independent 60 Hz deadline. LCD redraws run separately at a 60 fps native target and 30 fps Fit Width target (30 fps native with the 40 MHz fallback). A slow draw no longer delays vblank; the 320×411 RGB565 transfer alone needs ~26.3 ms at 80 MHz.
- Kept the same Fit Width box filter. Horizontal resampling runs once per source line. Two DMA buffers overlap strip preparation and transmission, and touch polling restores the LCD write window only when it actually interrupted LCD traffic. A host comparison matched all 131,520 output pixels, including every strip boundary, on a deterministic RGB565 frame against the old formula.
- The audio refill task services I2S independently of the display. Touch is sampled within each redraw and in the time left before the next redraw.
- Serial output separates game emulation Hz, video fps, render time and missed CPU deadlines. A local E32R40T_PERF_BENCH build exposes UART commands g/p/d to launch Galaga/Pac-Man/Dig Dug and n/w to select Native/Fit Width in memory. The normal build has no UART game controls.

## Physical benchmark, 2026-12-03

On the 4-inch CYD, Galaga after the original self-test settled at 60.0 emulated frames/s in both views. Pixel Perfect displayed 60.0 fps (~14.7 ms to render); Fit Width displayed 30.0 fps (~29.5–29.6 ms to render). In the middle of steady Fit Width, two consecutive 240-frame CPU windows reported zero late frames. Switching views mid-game with the benchmark UART caused brief outliers; the normal touch settings switch views from the menu, not during play. Benchmark ran attract mode, without physical touch input or listening tests. The bootloader upload resets the RTC calibration; recalibrate after the flash when prompted.

## Animation and controls (v2.3.1)

The 4-inch Galaga renderer now samples complete tile and sprite snapshots at the emulated frame boundary rather than reading RAM during Z80 writes. It waits briefly if a native draw is about to repeat a snapshot and counts repeats, skips, and sprite RAM revisions independently of LCD FPS. On-device v2.3 benchmark, after the self-test: native 60 Hz emulation and 60 fps LCD, zero native repeats or skips over the sampled steady ready windows; Fit Width 60 Hz emulation, 30 fps video. Sprite changes are content-dependent, not expected to be 60 every second. Attract mode only; actual play controls, audio loudness, and cycle-accurate equivalence to the original arcade remain unverified. No Z80 instruction-budget or ROM changes.

Display choices register on press and have larger touch targets. For Galaga, a hold on either outer third moves immediately; a drag overrides the hold direction. The Settings volume bar has ten nonzero gain steps and no mute. Volume stays set when a game returns to the menu, but not across a power cycle, as with the RTC-retained calibration. The regular v2.3.1 firmware was installed and verified booting on the 4-inch board.

## Galaga repeat-tap responsiveness (v2.3.3)

- The 4-inch build now holds each discrete Galaga fire tap for 30 ms instead of 130 ms. The 51xx controller detects a new press only after it has sampled a release. Previously all eight quick taps could look like one long press. Movement, drag, held-touch autofire, touch calibration, other games, rendering, and CPU timing are unchanged.
- Local stock-ROM controller harness: 130 ms produced one fire edge for eight taps at 50, 80, or 120 ms spacing. The 30 ms build produced eight edges, with no duplicates, at each spacing for all 17 tested phase offsets (408/408). The synthetic touch handler also passed tap, release, drag, menu guard, and other-game fire-retention checks. These tests do not measure the physical stylus, photon latency, or whether every fire press launches a projectile while the game's shot slots are full.
- Separate opcode-cost instrumentation after boot (1,000 emulated frames) estimated average 39,478 / 50,201 / 58,968 T-states per frame across the three Z80s; not an instruction-cycle-accurate trace and excludes interrupt acknowledge. The reference board target is 50,688 T-states per CPU per frame, at 60.606 Hz. The mismatch is not a uniform speed factor and no multiplier was applied.
