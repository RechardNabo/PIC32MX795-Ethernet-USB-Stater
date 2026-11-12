"""Software-only tests for the PIC32 HTTP transport and test fixtures.

No hardware is touched: FakeOpener scripts responses and the tests verify
request construction, JSON parsing, error mapping and the API wrappers.
"""

import json

import pytest

from pic32_http import Pic32HttpError, Pic32HttpTransport


class TestUrlConstruction:
    def test_default_host_and_port(self):
        t = Pic32HttpTransport()
        assert t.host == "192.168.1.151"
        assert t.port == 80

    def test_path_is_prefixed_with_slash(self, pic32, fake_opener):
        fake_opener.routes["/api/leds"] = {"mode": "Running"}
        pic32.get_json("api/leds")          # no leading slash
        assert fake_opener.requests[0][0].endswith("/api/leds")

    def test_full_url_contains_host_port_path(self, fake_opener):
        fake_opener.routes["/api/network"] = {"link": 1}
        t = Pic32HttpTransport(host="10.1.2.3", port=8080, opener=fake_opener)
        t.network()
        assert fake_opener.requests[0][0] == "http://10.1.2.3:8080/api/network"


class TestJsonParsing:
    def test_get_json_returns_dict(self, pic32, fake_opener):
        fake_opener.routes["/api/leds"] = {"mode": "Running", "speed": 100}
        data = pic32.get_json("/api/leds")
        assert data["mode"] == "Running"
        assert data["speed"] == 100

    def test_get_json_rejects_invalid_json(self, pic32, fake_opener):
        fake_opener.routes["/api/leds"] = "{not json"
        with pytest.raises(Pic32HttpError, match="invalid JSON"):
            pic32.get_json("/api/leds")

    def test_get_json_rejects_non_object_json(self, pic32, fake_opener):
        fake_opener.routes["/api/leds"] = [1, 2, 3]
        with pytest.raises(Pic32HttpError, match="non-object"):
            pic32.get_json("/api/leds")

    def test_transport_error_is_wrapped(self, pic32, fake_opener):
        fake_opener.routes["/api/leds"] = OSError("connection refused")
        with pytest.raises(Pic32HttpError, match="connection refused"):
            pic32.get_json("/api/leds")


class TestApiWrappers:
    """Each convenience wrapper must hit the documented route."""

    @pytest.mark.parametrize(
        "wrapper,route",
        [
            ("status", "/api/status"),
            ("leds", "/api/leds"),
            ("switches", "/api/switches"),
            ("resources", "/api/resources"),
            ("network", "/api/network"),
            ("usb_status", "/api/usbstatus"),
        ],
    )
    def test_wrapper_hits_expected_route(self, pic32, fake_opener, wrapper, route):
        fake_opener.routes[route] = {"ok": True}
        getattr(pic32, wrapper)()
        assert fake_opener.requests[0][0].endswith(route)

    def test_usb_files_root_has_no_query(self, pic32, fake_opener):
        fake_opener.routes["/api/usbfiles"] = {"ok": True, "files": []}
        pic32.usb_files()
        assert "?" not in fake_opener.requests[0][0]

    def test_usb_files_encodes_path(self, pic32, fake_opener):
        fake_opener.routes["/api/usbfiles"] = {"ok": True, "files": []}
        pic32.usb_files("System Volume Information")
        url = fake_opener.requests[0][0]
        assert "System%20Volume%20Information" in url

    def test_usb_file_encodes_path(self, pic32, fake_opener):
        fake_opener.routes["/api/usbfile"] = {"ok": True, "hex": "3c73"}
        pic32.usb_file("WBDesign20.svg")
        assert "path=WBDesign20.svg" in fake_opener.requests[0][0]

    def test_usb_file_encodes_traversal_attempt(self, pic32, fake_opener):
        """The client percent-encodes; the board must still reject '..'."""
        fake_opener.routes["/api/usbfile"] = {"ok": False}
        pic32.usb_file("../etc/passwd")
        assert "%2F" in fake_opener.requests[0][0] or "%2e" in fake_opener.requests[0][0].lower()
