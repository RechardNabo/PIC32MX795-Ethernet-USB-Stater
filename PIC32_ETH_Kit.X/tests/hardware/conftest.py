"""Fixtures for software-only and hardware-in-the-loop tests.

Hardware mode uses PIC32_HOST (default 192.168.1.151), PIC32_PORT (80),
and PIC32_TIMEOUT (3 seconds). Enable with::

    set PIC32_TRANSPORT=hardware
    pytest -m hardware

Software mode (default) never touches the network: the transport's HTTP
layer is replaced by a fake, and tests exercise request building, JSON
parsing, error mapping and API wrappers against canned responses.
"""

import io
import json
import os

import pytest

from pic32_http import Pic32HttpError, Pic32HttpTransport


class FakeResponse(io.BytesIO):
    """Minimal file-like response for the injected opener."""

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()
        return False


class FakeOpener:
    """Scriptable stand-in for urllib.request.urlopen.

    ``routes`` maps a URL path to either a JSON-serialisable object, a raw
    string body, or an Exception instance to raise.
    """

    def __init__(self, routes=None):
        self.routes = dict(routes or {})
        self.requests = []          # every (url, timeout) seen

    def __call__(self, req, timeout=None):
        url = req.full_url
        self.requests.append((url, timeout))
        path = url.split("://", 1)[1].split("/", 1)[1]
        path = "/" + path.split("?", 1)[0]
        if path not in self.routes:
            raise OSError(f"no route for {path}")
        result = self.routes[path]
        if isinstance(result, Exception):
            raise result
        if isinstance(result, (dict, list)):
            body = json.dumps(result).encode("utf-8")
        elif isinstance(result, str):
            body = result.encode("utf-8")
        else:
            body = bytes(result)
        return FakeResponse(body)


@pytest.fixture
def fake_opener():
    return FakeOpener()


@pytest.fixture
def pic32(fake_opener):
    """Transport under test. Hardware mode swaps in the real urlopen."""
    if os.environ.get("PIC32_TRANSPORT", "mock").lower() == "hardware":
        try:
            port = int(os.environ.get("PIC32_PORT", "80"))
            timeout = float(os.environ.get("PIC32_TIMEOUT", "3.0"))
        except ValueError as error:
            pytest.fail(f"Invalid PIC32 connection setting: {error}")
        return Pic32HttpTransport(
            host=os.environ.get("PIC32_HOST", "192.168.1.151"),
            port=port,
            timeout=timeout,
        )

    return Pic32HttpTransport(opener=fake_opener)
