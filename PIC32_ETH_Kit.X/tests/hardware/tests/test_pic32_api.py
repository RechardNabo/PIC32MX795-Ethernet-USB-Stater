"""Live-board API tests — run only with PIC32_TRANSPORT=hardware.

    set PIC32_TRANSPORT=hardware
    set PIC32_HOST=192.168.1.151
    pytest -m hardware

These verify the real firmware end to end: dashboard page, every JSON API,
USB host status/capacity, and JSON sanity (the class of bug that produced
"Unexpected token" in the browser).
"""

import json
import os

import pytest

pytestmark = [
    pytest.mark.hardware,
    pytest.mark.skipif(
        os.environ.get("PIC32_TRANSPORT", "mock").lower() != "hardware",
        reason="hardware mode not enabled (set PIC32_TRANSPORT=hardware)",
    ),
]


def _json_sane(text: str) -> bool:
    """Parse the body strictly — catches trailing-garbage regressions."""
    try:
        json.loads(text)
        return True
    except json.JSONDecodeError:
        return False


def test_dashboard_page_served(pic32):
    body = pic32.get_text("/")
    assert "</html>" in body
    assert "usbStorage" in body          # USB Host tab is present


def test_api_status_shape(pic32):
    data = pic32.status()
    for key in ("link", "ip", "uptime", "fw", "usbStorage", "console"):
        assert key in data, f"missing {key}"
    assert data["ip"] == "192.168.1.151"
    assert isinstance(data["console"], str)


def test_api_leds_shape(pic32):
    data = pic32.leds()
    assert data["mode"] in ("Running", "Chase", "Comet", "Off") or isinstance(data["mode"], str)
    assert isinstance(data["speed"], int)
    assert data["allOn"] in (0, 1, True, False)


def test_api_network_shape(pic32):
    data = pic32.network()
    assert data["link"] in (0, 1)
    assert "." in data["ip"]


def test_api_resources_shape(pic32):
    data = pic32.resources()
    for key in ("ramUsed", "ramTotal", "ramPct", "loopRate", "cpuLoad"):
        assert key in data
    assert 0 <= data["ramPct"] <= 100


def test_api_usbstatus_shape(pic32):
    data = pic32.usb_status()
    assert data["ok"] is True
    assert data["status"] in (
        "starting", "no-media", "mounting", "mounted",
        "unformatted", "unsupported", "error",
    )
    assert data["mounted"] in (True, False)
    assert isinstance(data["capacityKB"], int)


def test_api_usbfiles_root_or_error(pic32):
    """Root listing must be valid JSON whether or not a drive is mounted."""
    data = pic32.usb_files()
    assert "ok" in data
    if data.get("ok"):
        assert isinstance(data["files"], list)
        for entry in data["files"]:
            assert "n" in entry and "s" in entry and "d" in entry


def test_api_usbdebug_stage0(pic32):
    """Raw-geometry probe must always answer with parseable JSON."""
    # usbdebug is not wrapped; hit it directly.
    data = pic32.get_json("/api/usbdebug?stage=0")
    assert "stage" in data
