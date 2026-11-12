"""HTTP transport for the PIC32 dashboard API.

The dashboard is a bare-metal HTTP/1.0 server on port 80 (static IP
192.168.1.151 by default). Every /api/* endpoint returns a single JSON
object; there is no auth and no persistent connection.

Pic32HttpTransport takes an injectable ``opener`` (anything with a
``open(req, timeout=...)`` returning a file-like object) so the request
and JSON-parsing logic is unit-testable without hardware.
"""

from __future__ import annotations

import json
import urllib.request
from typing import Any, Callable, Optional


class Pic32HttpError(RuntimeError):
    """Raised when the board cannot be reached or returns bad data."""


class Pic32HttpTransport:
    """Minimal GET-only client for the PIC32 dashboard.

    Parameters
    ----------
    host : str
        Board IP or hostname (default 192.168.1.151).
    port : int
        HTTP port (default 80).
    timeout : float
        Per-request timeout in seconds.
    opener : callable, optional
        ``opener(request, timeout) -> file-like``. Defaults to
        ``urllib.request.urlopen``. Inject a fake in software-mode tests.
    """

    def __init__(
        self,
        host: str = "192.168.1.151",
        port: int = 80,
        timeout: float = 3.0,
        opener: Optional[Callable[..., Any]] = None,
    ) -> None:
        self.host = host
        self.port = port
        self.timeout = timeout
        self._opener = opener if opener is not None else urllib.request.urlopen

    # -- internals ------------------------------------------------------

    def _url(self, path: str) -> str:
        if not path.startswith("/"):
            path = "/" + path
        return f"http://{self.host}:{self.port}{path}"

    def get_text(self, path: str) -> str:
        """GET ``path`` and return the decoded body."""
        req = urllib.request.Request(self._url(path), method="GET")
        try:
            with self._opener(req, timeout=self.timeout) as resp:
                return resp.read().decode("utf-8", errors="replace")
        except Pic32HttpError:
            raise
        except Exception as exc:  # noqa: BLE001 - transport boundary
            raise Pic32HttpError(f"GET {path} failed: {exc}") from exc

    def get_json(self, path: str) -> dict:
        """GET ``path`` and parse the JSON body."""
        text = self.get_text(path)
        try:
            data = json.loads(text)
        except json.JSONDecodeError as exc:
            raise Pic32HttpError(
                f"GET {path} returned invalid JSON: {exc}"
            ) from exc
        if not isinstance(data, dict):
            raise Pic32HttpError(f"GET {path} returned non-object JSON")
        return data

    # -- convenience wrappers -------------------------------------------

    def status(self) -> dict:
        return self.get_json("/api/status")

    def leds(self) -> dict:
        return self.get_json("/api/leds")

    def switches(self) -> dict:
        return self.get_json("/api/switches")

    def resources(self) -> dict:
        return self.get_json("/api/resources")

    def network(self) -> dict:
        return self.get_json("/api/network")

    def usb_status(self) -> dict:
        return self.get_json("/api/usbstatus")

    def usb_files(self, path: str = "") -> dict:
        from urllib.parse import quote

        query = f"?path={quote(path, safe='')}" if path else ""
        return self.get_json(f"/api/usbfiles{query}")

    def usb_file(self, path: str) -> dict:
        from urllib.parse import quote

        return self.get_json(f"/api/usbfile?path={quote(path, safe='')}")
