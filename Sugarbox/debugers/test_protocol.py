"""
Protocol integration tests for the Sugarbox debug server.

Each test calls the corresponding helper from test_step.py and asserts
zero failures.  The 'emulator' fixture (conftest.py) owns the process
lifecycle; all tests share the same session-scoped connection.
"""

import json
import time
import socket as _socket

import pytest

from test_step import get_pc, get_state, recv_event, recv_msg, send, wait_running
from test_step import (
    test_nop_steps            as _nop_steps,
    test_call_stepover        as _call_stepover,
    test_conditional_call_stepover as _conditional_call_stepover,
    test_djnz_stepover        as _djnz_stepover,
    test_rst_stepover         as _rst_stepover,
    test_ldir_stepover        as _ldir_stepover,
    test_step_in              as _step_in,
    test_step_out             as _step_out,
    test_set_breakpoints      as _set_breakpoints,
    test_read_memory          as _read_memory,
    test_set_registers_primed as _set_registers_primed,
    test_async_events         as _async_events,
    test_restart              as _restart,
    test_disconnect_reconnect as _disconnect_reconnect,
)


# ── Step-over tests ──────────────────────────────────────────────────────────

def test_nop(emulator):
    sock, reader = emulator
    assert _nop_steps(sock, reader) == 0


def test_call(emulator):
    sock, reader = emulator
    assert _call_stepover(sock, reader) == 0


def test_conditional_call(emulator):
    sock, reader = emulator
    assert _conditional_call_stepover(sock, reader) == 0


def test_djnz(emulator):
    sock, reader = emulator
    assert _djnz_stepover(sock, reader) == 0


def test_rst(emulator):
    sock, reader = emulator
    assert _rst_stepover(sock, reader) == 0


def test_ldir(emulator):
    sock, reader = emulator
    assert _ldir_stepover(sock, reader) == 0


# ── Step-in / step-out ───────────────────────────────────────────────────────

def test_stepin(emulator):
    sock, reader = emulator
    assert _step_in(sock, reader) == 0


def test_stepout(emulator):
    sock, reader = emulator
    assert _step_out(sock, reader) == 0


# ── Breakpoints ──────────────────────────────────────────────────────────────

def test_breakpoints(emulator):
    sock, reader = emulator
    assert _set_breakpoints(sock, reader) == 0


# ── Memory / registers ───────────────────────────────────────────────────────

def test_memory(emulator):
    sock, reader = emulator
    assert _read_memory(sock, reader) == 0


def test_registers_primed(emulator):
    sock, reader = emulator
    assert _set_registers_primed(sock, reader) == 0


# ── Async events ─────────────────────────────────────────────────────────────

def test_async(emulator):
    sock, reader = emulator
    assert _async_events(sock, reader) == 0


# ── Reset ────────────────────────────────────────────────────────────────────

def test_reset(emulator):
    sock, reader = emulator
    assert _restart(sock, reader) == 0


# ── Malformed requests ───────────────────────────────────────────────────────
# Each of these used to terminate Sugarbox (an uncaught JSON type_error) or
# make it index past a fixed array (bank, drive, side, track). The server has
# to answer with an error and keep serving.

_MALFORMED = [
    ("not_an_object_number", "42"),
    ("not_an_object_array", "[1,2]"),
    ("address_as_string", {"cmd": "readMemory", "address": "0x100", "size": 4}),
    ("bytes_not_an_array", {"cmd": "writeMemory", "address": 0x4000, "bytes": 5}),
    ("pc_as_string", {"cmd": "setRegisters", "pc": "abc"}),
    ("setpc_as_string", {"cmd": "setPC", "address": "abc"}),
    ("settings_not_an_array", {"cmd": "setEmulatorSettings", "settings": 3}),
    ("read_ram_bank_out_of_range", {"cmd": "readMemory", "address": 0, "size": 16, "memType": "ram", "bank": 100}),
    ("read_rom_bank_out_of_range", {"cmd": "readMemory", "address": 0, "size": 16, "memType": "rom", "bank": 100000}),
    ("disassemble_bank_out_of_range", {"cmd": "disassemble", "address": 0, "count": 4, "memType": "ram", "bank": 100}),
    ("insert_disk_drive_out_of_range", {"cmd": "insertDisk", "drive": 5, "path": "/nonexistent.dsk"}),
    ("insert_disk_negative_drive", {"cmd": "insertDisk", "drive": -1, "path": "/nonexistent.dsk"}),
    ("track_raw_negative_drive", {"cmd": "getTrackRaw", "drive": -1, "side": 0, "track": 0}),
    ("track_raw_negative_side", {"cmd": "getTrackRaw", "drive": 0, "side": -1, "track": 0}),
    ("track_raw_negative_track", {"cmd": "getTrackRaw", "drive": 0, "side": 0, "track": -1}),
]


@pytest.mark.parametrize("payload", [p for _, p in _MALFORMED], ids=[n for n, _ in _MALFORMED])
def test_malformed_request_is_refused(emulator, payload):
    sock, reader = emulator
    line = payload if isinstance(payload, str) else json.dumps(payload)
    sock.sendall((line + "\n").encode())
    assert "error" in recv_msg(reader)
    # Still serving.
    assert isinstance(get_pc(sock, reader), int)


def test_evaluate_with_bank_out_of_range_gives_no_value(emulator):
    sock, reader = emulator
    resp = send(sock, reader, {"cmd": "evaluate", "expression": "rom[999]:0x0000"})
    assert resp.get("text") == "?"
    assert isinstance(get_pc(sock, reader), int)


# ── Pause while running ──────────────────────────────────────────────────────
# A halt is taken between two emulation slices: the emulation loop does not see it
# happen, so Break() has to send the stopped event itself.

def test_halt_while_running_sends_stopped(emulator):
    sock, reader = emulator
    send(sock, reader, {"cmd": "continue"})
    wait_running(sock, reader)
    sock.sendall((json.dumps({"cmd": "halt"}) + "\n").encode())
    event = recv_event(sock, reader, timeout=5.0)
    assert event.get("event") == "stopped"
    assert event["body"]["reason"] == "pause"
    assert get_state(sock, reader)["running"] == "false"


# ── Reconnect (runs after connection is closed at session teardown) ───────────
# This test is intentionally last; it opens its own connection.

def test_reconnect(emulator):
    sock, reader = emulator[0], emulator[1]
    host, port = sock.getpeername()
    # Close shared connection so the server loops back to accept()
    reader.close()
    sock.close()
    assert _disconnect_reconnect(host, port) == 0
    # Restore the shared connection so later tests (conformance) can use it.
    new_sock = _socket.create_connection((host, port), timeout=10)
    emulator[0] = new_sock
    emulator[1] = new_sock.makefile("r")


# ── Peripherals ──────────────────────────────────────────────────────────────

def test_list_devices_gives_the_default_connectors(emulator):
    sock, reader = emulator
    resp = send(sock, reader, {"cmd": "listDevices"})
    assert resp.get("status") == "ok"
    plugged = resp["plugged"]
    assert plugged["expansion"] == []
    assert plugged["printer"] == "idle_printer"
    assert plugged["joystick"] == ["joystick", None]
    assert plugged["aux"] is None
    assert [d["id"] for d in resp["catalog"]["aux"]] == ["trojan_phazer"]
    ids = [d["id"] for d in resp["catalog"]["expansion"]]
    assert "playcity" in ids and "multiface2" in ids and "lightpen" in ids
    assert "dmp2000" in [d["id"] for d in resp["catalog"]["printer"]]
    assert [d["id"] for d in resp["catalog"]["joystick"][0]] == ["joystick", "amx_mouse", "west_phaser", "gunstick"]
    assert [d["id"] for d in resp["catalog"]["joystick"][1]] == ["joystick"]


def test_amx_mouse_on_com1(emulator):
    sock, reader = emulator
    # Replaces the joystick on COM1, as the printer device is replaced
    resp = send(sock, reader, {"cmd": "plugDevice", "connector": "joystick", "id": "amx_mouse", "common": 0})
    assert resp["plugged"]["joystick"] == ["amx_mouse", None]
    dev = send(sock, reader, {"cmd": "getDevice", "id": "amx_mouse"})
    assert dev["commons"][0]["plugged"] is True and dev["pendingX"] == 0
    assert "error" in send(sock, reader, {"cmd": "plugDevice", "connector": "joystick", "id": "amx_mouse", "common": 1})
    resp = send(sock, reader, {"cmd": "plugDevice", "connector": "joystick", "id": "joystick", "common": 0})
    assert resp["plugged"]["joystick"] == ["joystick", None]


def test_plug_and_unplug_expansion_cards(emulator):
    sock, reader = emulator
    resp = send(sock, reader, {"cmd": "plugDevice", "connector": "expansion", "id": "multiface2"})
    assert resp["plugged"]["expansion"] == ["multiface2"]
    resp = send(sock, reader, {"cmd": "plugDevice", "connector": "expansion", "id": "playcity", "position": 0})
    assert resp["plugged"]["expansion"] == ["playcity", "multiface2"]

    dev = send(sock, reader, {"cmd": "getDevice", "id": "multiface2"})
    assert dev["plugged"] is True and dev["pagedIn"] is False

    for card in ("playcity", "multiface2"):
        resp = send(sock, reader, {"cmd": "unplugDevice", "connector": "expansion", "id": card})
    assert resp["plugged"]["expansion"] == []
    assert "error" in send(sock, reader, {"cmd": "multifaceStop"})


def test_printer_output_is_saved(emulator, tmp_path):
    sock, reader = emulator
    resp = send(sock, reader, {"cmd": "plugDevice", "connector": "printer", "id": "dmp2000"})
    assert resp["plugged"]["printer"] == "dmp2000"
    pdf = tmp_path / "out.pdf"
    resp = send(sock, reader, {"cmd": "savePrinterOutput", "format": "pdf", "path": str(pdf)})
    assert resp.get("status") == "ok"
    assert pdf.read_bytes().startswith(b"%PDF-1.4")
    assert send(sock, reader, {"cmd": "clearPrinterOutput"}).get("status") == "ok"
    resp = send(sock, reader, {"cmd": "plugDevice", "connector": "printer", "id": "idle_printer"})
    assert resp["plugged"]["printer"] == "idle_printer"


@pytest.mark.parametrize("payload", [
    {"cmd": "plugDevice", "connector": "expansion", "id": "teletype"},
    {"cmd": "plugDevice", "connector": "expansion", "id": 3},
    {"cmd": "plugDevice", "connector": "joystick", "id": "joystick", "common": 5},
    {"cmd": "unplugDevice", "connector": "expansion", "id": "playcity"},
    {"cmd": "getDevice", "id": "teletype"},
    {"cmd": "savePrinterOutput", "format": "doc", "path": "/tmp/x"},
], ids=["unknown_card", "id_not_a_string", "common_out_of_range", "unplug_not_plugged", "unknown_device", "bad_format"])
def test_peripheral_request_is_refused(emulator, payload):
    sock, reader = emulator
    assert "error" in send(sock, reader, payload)
    assert isinstance(get_pc(sock, reader), int)


def test_light_pen(emulator):
    sock, reader = emulator
    resp = send(sock, reader, {"cmd": "plugDevice", "connector": "expansion", "id": "lightpen"})
    assert resp["plugged"]["expansion"] == ["lightpen"]
    dev = send(sock, reader, {"cmd": "getDevice", "id": "lightpen"})
    assert dev["plugged"] is True and dev["aimX"] == -1 and "r16" in dev
    resp = send(sock, reader, {"cmd": "unplugDevice", "connector": "expansion", "id": "lightpen"})
    assert resp["plugged"]["expansion"] == []


def test_light_guns(emulator):
    sock, reader = emulator
    resp = send(sock, reader, {"cmd": "plugDevice", "connector": "joystick", "id": "gunstick", "common": 0})
    assert resp["plugged"]["joystick"] == ["gunstick", None]
    dev = send(sock, reader, {"cmd": "getDevice", "id": "gunstick"})
    assert dev["commons"][0]["plugged"] is True and "flashes" in dev
    resp = send(sock, reader, {"cmd": "plugDevice", "connector": "expansion", "id": "magnum_phaser"})
    assert resp["plugged"]["expansion"] == ["magnum_phaser"]
    send(sock, reader, {"cmd": "unplugDevice", "connector": "expansion", "id": "magnum_phaser"})
    resp = send(sock, reader, {"cmd": "plugDevice", "connector": "joystick", "id": "joystick", "common": 0})
    assert resp["plugged"]["joystick"] == ["joystick", None]


def test_rom_board(emulator, tmp_path):
    sock, reader = emulator
    resp = send(sock, reader, {"cmd": "plugDevice", "connector": "expansion", "id": "rom_board"})
    assert resp["plugged"]["expansion"] == ["rom_board"]
    rom = tmp_path / "test.rom"
    rom.write_bytes(bytes([1, 1, 0, 0, 0x09, 0xC0, 0xC9, 0, 0, ord("T"), ord("S"), ord("T") | 0x80, 0]))
    assert send(sock, reader, {"cmd": "setRomBoardSocket", "socket": 4, "path": str(rom)}).get("status") == "ok"
    dev = send(sock, reader, {"cmd": "getDevice", "id": "rom_board"})
    assert dev["sockets"] == [{"socket": 4, "file": str(rom), "name": "TST"}]
    assert "error" in send(sock, reader, {"cmd": "setRomBoardSocket", "socket": 16, "path": ""})
    assert "error" in send(sock, reader, {"cmd": "setRomBoardSocket", "socket": 1, "path": "/nonexistent.rom"})
    assert send(sock, reader, {"cmd": "setRomBoardSocket", "socket": 4, "path": ""}).get("status") == "ok"
    send(sock, reader, {"cmd": "unplugDevice", "connector": "expansion", "id": "rom_board"})


def test_devices_describe_themselves(emulator):
    sock, reader = emulator
    resp = send(sock, reader, {"cmd": "listDevices"})
    playcity = next(d for d in resp["catalog"]["expansion"] if d["id"] == "playcity")
    assert playcity["category"] == "sound" and playcity["description"]
    assert "CPC 6128" in playcity["machines"] and "GX4000" not in playcity["machines"]
    trojan = resp["catalog"]["aux"][0]
    assert trojan["machines"] == ["464 Plus", "6128 Plus", "GX4000"]
    assert trojan["worksHere"] is bool(resp["auxPresent"])

    dev = send(sock, reader, {"cmd": "getDevice", "id": "dmp2000"})
    assert dev["category"] == "printer"
    assert dev["settings"] == [{"key": "AutoLineFeed", "label": dev["settings"][0]["label"], "type": "bool",
                                "value": "0", "default": "0", "help": dev["settings"][0]["help"], "note": ""}]
    sockets = send(sock, reader, {"cmd": "getDevice", "id": "rom_board"})["settings"]
    assert [s["key"] for s in sockets] == ["Socket_%d" % i for i in range(16)]
    assert all(s["type"] == "file" and s["filter"] == "*.rom;*.bin" for s in sockets)


def test_device_settings(emulator, tmp_path):
    sock, reader = emulator
    # Bool : a string, or a JSON boolean
    resp = send(sock, reader, {"cmd": "setDeviceSetting", "id": "dmp2000", "key": "AutoLineFeed", "value": True})
    assert resp.get("status") == "ok" and resp["value"] == "1"
    assert send(sock, reader, {"cmd": "getDevice", "id": "dmp2000"})["autoLineFeed"] is True
    assert "error" in send(sock, reader, {"cmd": "setDeviceSetting", "id": "dmp2000", "key": "AutoLineFeed", "value": "yes"})
    resp = send(sock, reader, {"cmd": "setDeviceSetting", "id": "dmp2000", "key": "AutoLineFeed", "value": "0"})
    assert resp["value"] == "0"

    # File : read by the emulator, the note names the ROM
    rom = tmp_path / "test.rom"
    rom.write_bytes(bytes([1, 1, 0, 0, 0x09, 0xC0, 0xC9, 0, 0, ord("T"), ord("S"), ord("T") | 0x80, 0]))
    resp = send(sock, reader, {"cmd": "setDeviceSetting", "id": "rom_board", "key": "Socket_5", "value": str(rom)})
    assert resp.get("status") == "ok" and resp["value"] == str(rom) and resp["note"].startswith("TST")
    resp = send(sock, reader, {"cmd": "setDeviceSetting", "id": "rom_board", "key": "Socket_5", "value": ""})
    assert resp.get("status") == "ok" and resp["value"] == ""


@pytest.mark.parametrize("payload", [
    {"cmd": "setDeviceSetting", "id": "teletype", "key": "AutoLineFeed", "value": "1"},
    {"cmd": "setDeviceSetting", "id": "dmp2000", "key": "Pitch", "value": "1"},
    {"cmd": "setDeviceSetting", "id": "dmp2000", "key": "AutoLineFeed"},
    {"cmd": "setDeviceSetting", "id": "dmp2000", "key": "AutoLineFeed", "value": [1]},
    {"cmd": "setDeviceSetting", "id": "rom_board", "key": "Socket_3", "value": "/nonexistent.rom"},
], ids=["unknown_device", "unknown_key", "no_value", "value_not_scalar", "file_not_read"])
def test_device_setting_is_refused(emulator, payload):
    sock, reader = emulator
    assert "error" in send(sock, reader, payload)
    assert isinstance(get_pc(sock, reader), int)


def test_device_buttons(emulator):
    sock, reader = emulator
    dev = send(sock, reader, {"cmd": "getDevice", "id": "m4"})
    assert [b["key"] for b in dev["buttons"]] == ["Hack"]
    assert dev["buttons"][0]["label"] == "HACK"
    # Queued for the emulation thread : a card not plugged ignores it
    assert send(sock, reader, {"cmd": "pressDeviceButton", "id": "m4", "key": "Hack"}).get("status") == "ok"
    assert isinstance(get_pc(sock, reader), int)


def test_multiface_stop_is_a_device_button(emulator):
    sock, reader = emulator
    dev = send(sock, reader, {"cmd": "getDevice", "id": "multiface2"})
    assert [b["key"] for b in dev["buttons"]] == ["Stop"]
    resp = send(sock, reader, {"cmd": "plugDevice", "connector": "expansion", "id": "multiface2"})
    assert resp["plugged"]["expansion"] == ["multiface2"]
    send(sock, reader, {"cmd": "continue"})
    wait_running(sock, reader)
    assert send(sock, reader, {"cmd": "pressDeviceButton", "id": "multiface2", "key": "Stop"}).get("status") == "ok"
    paged_in = False
    for _ in range(50):
        if send(sock, reader, {"cmd": "getDevice", "id": "multiface2"}).get("pagedIn"):
            paged_in = True
            break
        time.sleep(0.05)
    sock.sendall((json.dumps({"cmd": "halt"}) + "\n").encode())
    assert recv_event(sock, reader, timeout=5.0).get("event") == "stopped"
    send(sock, reader, {"cmd": "unplugDevice", "connector": "expansion", "id": "multiface2"})
    assert paged_in


@pytest.mark.parametrize("payload", [
    {"cmd": "pressDeviceButton", "id": "m4", "key": "Reset"},
    {"cmd": "pressDeviceButton", "id": "nodevice", "key": "Hack"},
    {"cmd": "pressDeviceButton", "id": "m4"},
], ids=["unknown_button", "unknown_device", "no_key"])
def test_device_button_is_refused(emulator, payload):
    sock, reader = emulator
    assert "error" in send(sock, reader, payload)
    assert isinstance(get_pc(sock, reader), int)


def test_aux_socket_needs_a_plus(emulator):
    sock, reader = emulator
    plus = send(sock, reader, {"cmd": "listDevices"}).get("auxPresent")
    resp = send(sock, reader, {"cmd": "plugDevice", "connector": "aux", "id": "trojan_phazer"})
    dev = send(sock, reader, {"cmd": "getDevice", "id": "trojan_phazer"})
    assert dev["socketPresent"] is bool(plus)
    if plus:
        assert resp["plugged"]["aux"] == "trojan_phazer" and dev["plugged"] is True
        resp = send(sock, reader, {"cmd": "unplugDevice", "connector": "aux"})
        assert resp["plugged"]["aux"] is None
    else:
        assert "error" in resp, "no AUX socket on this machine"
        assert dev["plugged"] is False
