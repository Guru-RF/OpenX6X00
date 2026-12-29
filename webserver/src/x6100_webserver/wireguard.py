"""One Linux WireGuard interface on the radio. No shell, wg-quick hooks or user-supplied command lines."""
import base64
import ipaddress
import os
import re
import subprocess
import threading
import time

from . import settings

DEVICE = "wg-radio"
LOCK = threading.Lock()  # the boot worker and both web listeners
LIMIT = 32768
INTERFACE = ("PrivateKey", "Address", "ListenPort", "MTU")
PEER = ("PublicKey", "PresharedKey", "AllowedIPs", "Endpoint", "PersistentKeepalive")


class ConfigError(ValueError):
    """Only field names from the lists above and line numbers may reach the page."""


def parse(text):
    """Return wg setconf input, addresses, routes and MTU. Missing fields point to their section header."""
    if not isinstance(text, str) or len(text) > LIMIT:
        raise ConfigError("Expected a WireGuard file of at most 32 KiB")
    addresses, routes, output = [], [], []
    mtu = 1420
    header = 0
    peer = False
    seen = set()

    def check_section():
        for field in (("PublicKey", "AllowedIPs") if peer else ("PrivateKey", "Address")):
            if field not in seen:
                raise ConfigError(f"Line {header} starts a section missing {field}")

    for line, raw in enumerate(text.splitlines(), 1):
        entry = raw.partition("#")[0].strip()
        if not entry:
            continue
        if entry == ("[Peer]" if header else "[Interface]"):
            if header:
                check_section()
                peer = True
            seen.clear()
            header = line
            output.append(entry)
            continue
        if not header:
            raise ConfigError(f"Line {line} needs [Interface]")
        name, sep, value = (s.strip() for s in entry.partition("="))
        if name not in (PEER if peer else INTERFACE):
            raise ConfigError(f"Line {line} has an unsupported field or section")
        if not sep or not value:
            raise ConfigError(f"Line {line} needs a value for {name}")
        if name in seen and name not in ("Address", "AllowedIPs"):
            raise ConfigError(f"Line {line} repeats {name}")
        seen.add(name)

        try:
            if name.endswith("Key"):
                key = base64.b64decode(value, validate=True)
                if len(key) != 32 or not any(key) or base64.b64encode(key).decode() != value:
                    raise ValueError
            elif name == "Address":
                for item in value.split(","):
                    addr = ipaddress.IPv4Interface(item.strip())
                    if not addr.network.prefixlen:
                        raise ValueError
                    addresses.append(addr)
                continue  # ip handles Address and MTU. Everything else goes to wg.
            elif name == "MTU":
                if not valid_number(value, 576):
                    raise ValueError
                mtu = int(value)
                continue
            elif name == "AllowedIPs":
                networks = [ipaddress.IPv4Network(item.strip()) for item in value.split(",")]
                routes.extend(networks)
                value = ", ".join(map(str, networks))
            elif name == "Endpoint":
                host, _, port = value.rpartition(":")
                if not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9.-]{0,252}", host) or not valid_number(port, 1):
                    raise ValueError
            elif name == "PersistentKeepalive" and value.lower() == "off":
                value = "0"
            elif not valid_number(value, 0):
                raise ValueError
        except ValueError:
            hint = " (use IPv4)" if name in ("Address", "AllowedIPs", "Endpoint") else ""
            raise ConfigError(f"Line {line} has an invalid {name}{hint}") from None
        output.append(f"{name} = {value}")

    if not header:
        raise ConfigError("Line 1 needs [Interface]")
    check_section()
    if not peer:
        raise ConfigError(f"Line {line + 1} needs [Peer]")
    return "\n".join(output) + "\n", addresses, routes, mtu


def valid_number(value, minimum):
    return re.fullmatch("[0-9]{1,5}", value) and minimum <= int(value) <= 65535


def secrets():
    """For the web server's redaction of other helpers' diagnostics."""
    try:
        with open(settings.WG_CONF, encoding="utf-8") as f:
            return re.findall(r"(?m)^\s*(?:PrivateKey|PresharedKey)\s*=\s*([^#\s]+)", f.read(LIMIT))
    except (OSError, UnicodeError):
        return []


def run(*args, config=None):
    # wg can quote a whole bad line on stderr. Never log it, or put the config in argv.
    return subprocess.run(args, input=config, text=True, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                          check=True, timeout=10, env=dict(os.environ, WG_ENDPOINT_RESOLUTION_RETRIES="0")).stdout


def status():
    state = dict(available=os.access(settings.WG_CMD, os.X_OK), configured=os.path.isfile(settings.WG_CONF),
                 enabled=os.path.isfile(settings.WG_ENABLED), up=False, handshake=0)
    if os.path.exists(settings.WG_FLAGS):
        try:
            with open(settings.WG_FLAGS) as f:
                up = int(f.read(), 0) & 1  # IFF_UP. WireGuard reports operstate "unknown" even when up.
            rows = run(settings.WG_CMD, "show", DEVICE, "latest-handshakes")
            state.update(up=bool(up), handshake=max((int(row.split()[-1]) for row in rows.splitlines()), default=0))
        except (OSError, subprocess.SubprocessError, ValueError, IndexError):
            state["unknown"] = True
    return state


# A default tunnel route must never send WireGuard's own packets back into the tunnel.
# Keep more specific routes (including the LAN), then use the tunnel for unmarked traffic.
TABLE = "51820"
RULES = (("priority", "32000", "table", "main", "suppress_prefixlength", "0"),
         ("priority", "32001", "fwmark", "0/0xffffffff", "table", TABLE))


def down(rules=None):
    if not os.path.exists(settings.WG_FLAGS):
        return
    if rules is None:
        mark = run(settings.WG_CMD, "show", DEVICE, "fwmark").strip()
        rules = RULES if mark == hex(int(TABLE)) else ()
    run("ip", "link", "delete", "dev", DEVICE)
    for rule in reversed(rules):
        run("ip", "rule", "del", *rule)


def up():
    with open(settings.WG_CONF, encoding="utf-8") as f:
        config, addresses, routes, mtu = parse(f.read(LIMIT + 1))
    added = []
    run("ip", "link", "add", "dev", DEVICE, "type", "wireguard")
    try:
        run(settings.WG_CMD, "setconf", DEVICE, "/proc/self/fd/0", config=config)
        for address in addresses:
            run("ip", "address", "add", str(address), "dev", DEVICE)
        run("ip", "link", "set", "dev", DEVICE, "mtu", str(mtu), "up")
        for route in set(routes) - {addr.network for addr in addresses}:
            if route.prefixlen:
                run("ip", "route", "add", str(route), "dev", DEVICE)
            else:
                run(settings.WG_CMD, "set", DEVICE, "fwmark", TABLE)
                run("ip", "route", "add", "default", "dev", DEVICE, "table", TABLE)
                for rule in RULES:
                    run("ip", "rule", "add", *rule)
                    added.append(rule)
    except Exception:
        down(added)
        raise


def boot():
    """The web server starts before WiFi and DNS are necessarily ready. Retry in the background."""
    for attempt in range(12):
        if attempt:
            time.sleep(5)
        with LOCK:
            if not os.path.isfile(settings.WG_ENABLED) or not os.path.isfile(settings.WG_CONF):
                return
            if os.path.exists(settings.WG_FLAGS):  # web server restarted with the tunnel running
                return
            try:
                up()
                return
            except (OSError, ValueError):
                return
            except subprocess.SubprocessError:
                pass
