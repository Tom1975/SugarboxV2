[← SugarboxV2](../README.md)

# Debugging

Both frontends have a built-in debugger (F5, F9, F10, F11). Sugarbox can also be driven from outside.

## Debug server

When started with `--ds <port>`, Sugarbox exposes a JSON-over-TCP protocol that lets external tools control the emulator:

- read/write registers and memory
- step / step-over / step-out / continue / pause
- set and clear breakpoints (address or label)
- read hardware state (CRTC, Gate Array, PSG, PPI, FDC, Tape)
- load snapshots and insert media
- send keyboard scancodes

The protocol is documented in [`Sugarbox/debugers/z80-debug-adapter/`](../Sugarbox/debugers/z80-debug-adapter/).

### Protocol conformance tests

```bash
# Install pytest
pip install pytest

# Run against a running emulator
cd Sugarbox/debugers
SUGARBOX_BINARY=../../build/Sugarbox/Sugarbox \
pytest test_protocol.py z80-debug-adapter/test_conformance.py -v
```

## VS Code debug extension

The [amstrad-cpc-debug](https://github.com/Tom1975/amstrad-cpc-debug) extension implements the Debug Adapter Protocol (DAP) on top of the debug server.

Features: source-level Z80 debugging, hardware panels (CRTC/ASIC, Gate Array, PSG, PPI, FDC, Tape), virtual keyboard, hex editor, label and address breakpoints.

See the [extension repository](https://github.com/Tom1975/amstrad-cpc-debug) for installation and usage.
