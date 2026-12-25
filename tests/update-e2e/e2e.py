#!/usr/bin/env python3
"""Updater end-to-end tests, run inside a distribution container by tests/update-e2e/inner.sh.

The real program (a test build: CMake SNOWFALL_UPDATE_E2E=ON) opens its real settings window off screen through the
hidden `snowfall update-e2e` command and talks HTTP to a fake GitHub served from this process: the releases API, the
302 redirect to the file host, the files, SHA256SUMS and SHA256SUMS.sig signed with a throwaway key made for this
run. Nothing here talks to the real GitHub.

Suites:
  package   (root) the container's own package manager: the old Snowfall package is installed, the update installs
            the new one through `pkexec` (a stub in PATH that records its command line and runs it)
  appimage  (an ordinary user) the AppImage replaced in place, plus the cases that do not depend on the install
            kind: bad and missing signatures, tampered files, same/older versions, network failures

Usage: e2e.py --suite package|appimage --build <build dir> --work <empty dir> --version <current version>
Exit code 0 when every case passed. Standard library only (every distribution image has python3).
"""

import argparse
import hashlib
import http.server
import json
import os
import shutil
import socketserver
import stat
import subprocess
import sys
import threading
import time
import traceback

NEW = "99.0.0"


# --- Expected file names: written out here on purpose, not taken from the program --------------------------------

def os_release(path="/etc/os-release"):
    out = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if "=" in line and not line.startswith("#"):
                k, v = line.split("=", 1)
                out[k] = v.strip().strip('"').strip("'")
    return out


def expected_package(osr, version):
    """(asset name, package manager command without the file) for the container's distribution."""
    i, v = osr.get("ID", ""), osr.get("VERSION_ID", "")
    if i == "debian" and v == "13":
        return f"snowfall_{version}_amd64.deb", ["pkexec", "apt-get", "install", "-y"]
    if i == "ubuntu":
        return f"snowfall_{version}_ubuntu{v}_amd64.deb", ["pkexec", "apt-get", "install", "-y"]
    if i == "fedora":
        return f"snowfall-{version}-1.fc{v}.x86_64.rpm", ["pkexec", "dnf", "install", "-y"]
    if i == "opensuse-tumbleweed":
        return f"snowfall-{version}-1.tw.x86_64.rpm", ["pkexec", "zypper", "--non-interactive", "install", "--allow-unsigned-rpm"]
    if i == "arch":
        return f"snowfall-{version}-1-x86_64.pkg.tar.zst", ["pkexec", "pacman", "-U", "--noconfirm"]
    raise SystemExit(f"e2e: no expected package for ID={i} VERSION_ID={v}")


def all_assets(version):
    """Every file a real release carries: the updater must pick exactly its own."""
    v = version
    return [
        f"snowfall_{v}_amd64.deb",
        f"snowfall_{v}_ubuntu24.04_amd64.deb",
        f"snowfall_{v}_ubuntu26.04_amd64.deb",
        f"snowfall_{v}_ubuntu26.10_amd64.deb",
        f"snowfall-{v}-1.fc43.x86_64.rpm",
        f"snowfall-{v}-1.fc44.x86_64.rpm",
        f"snowfall-{v}-1.fc45.x86_64.rpm",
        f"snowfall-{v}-1.tw.x86_64.rpm",
        f"snowfall-{v}-1-x86_64.pkg.tar.zst",
        f"Snowfall-{v}-x86_64.AppImage",
        f"Snowfall-{v}-windows-setup.exe",
        f"Snowfall-{v}-windows-portable.zip",
    ]


# --- Fake GitHub --------------------------------------------------------------------------------------------------

class Release:
    """Files of the fake release (name -> bytes) and how each scenario serves them."""

    def __init__(self, files, sums, sig_good, sig_rogue):
        self.files = files
        self.sums = sums
        self.sig_good = sig_good
        self.sig_rogue = sig_rogue


# Scenario name -> behaviour. Keys: tag, omit (assets left out of the JSON), missing (404), tamper (other bytes than
# SHA256SUMS lists), sig (good|rogue|swap: good for the first request, rogue afterwards), latest (status, headers,
# body) instead of the JSON, hang (the API never answers), truncate (the file breaks off mid-transfer).
SCENARIOS = {
    "good": {},
    "same": {"tag": "CURRENT"},
    "older": {"tag": "0.1.0"},
    "tampered": {"tamper": "PACKAGE"},
    "rogue": {"sig": "rogue"},
    "swap": {"sig": "swap"},
    "nosig": {"omit": ["SHA256SUMS.sig"]},
    "nosums": {"omit": ["SHA256SUMS", "SHA256SUMS.sig"]},
    "sig404": {"missing": ["SHA256SUMS.sig"]},
    "pkg404": {"missing": ["PACKAGE"]},
    "truncate": {"truncate": "PACKAGE"},
    "ratelimit": {"latest": (403, {"X-RateLimit-Limit": "60", "X-RateLimit-Remaining": "0", "X-RateLimit-Reset": "RESET",
                                   "Content-Type": "application/json"},
                             b'{"message":"API rate limit exceeded for 203.0.113.7. (But here\'s the good news: Authenticated '
                             b'requests get a higher rate limit.)","documentation_url":"https://docs.github.com/rest"}')},
    "toomany": {"latest": (429, {"Retry-After": "60", "Content-Type": "application/json"}, b'{"message":"Too Many Requests"}')},
    "servererror": {"latest": (500, {}, b"oops")},
    "garbage": {"latest": (200, {"Content-Type": "application/json"}, b"<html>captive portal</html>")},
    "hang": {"hang": True},
}


class FakeGitHub:
    def __init__(self, release, current, package_name):
        self.release = release
        self.current = current
        self.package_name = package_name
        self.requests = []  # (scenario, kind, name)
        self.sig_requests = {}
        self.lock = threading.Lock()
        outer = self

        class Handler(http.server.BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def log_message(self, *args):
                pass

            def do_GET(self):
                try:
                    outer.handle(self)
                except (BrokenPipeError, ConnectionResetError):
                    pass

        class Server(socketserver.ThreadingMixIn, http.server.HTTPServer):
            daemon_threads = True

            def handle_error(self, request, client_address):
                # The program hanging up early (timeouts, aborted downloads) is part of the tests, not an error.
                if not isinstance(sys.exc_info()[1], (BrokenPipeError, ConnectionResetError)):
                    super().handle_error(request, client_address)

        self.httpd = Server(("127.0.0.1", 0), Handler)
        self.port = self.httpd.server_address[1]
        threading.Thread(target=self.httpd.serve_forever, daemon=True).start()

    def base(self, scenario):
        return f"http://127.0.0.1:{self.port}/{scenario}"

    def api(self, scenario):
        return self.base(scenario) + "/releases/latest"

    def reset(self):
        with self.lock:
            self.requests.clear()
            self.sig_requests.clear()

    def fetched(self, kind=None, name=None):
        with self.lock:
            return [r for r in self.requests if (kind is None or r[1] == kind) and (name is None or r[2] == name)]

    def _resolve(self, names):
        return [self.package_name if n == "PACKAGE" else n for n in names]

    def handle(self, h):
        parts = h.path.split("/", 3)  # "", scenario, kind, rest
        if len(parts) < 4 or parts[1] not in SCENARIOS:
            return self.send(h, 404, b"no such scenario")
        scenario, kind, rest = parts[1], parts[2], parts[3]
        sc = SCENARIOS[scenario]
        with self.lock:
            self.requests.append((scenario, kind, rest))
        if kind == "releases" and rest == "latest":
            if sc.get("hang"):
                time.sleep(30)
                return
            if "latest" in sc:
                status, headers, body = sc["latest"]
                headers = {k: (str(int(time.time()) + 1800) if v == "RESET" else v) for k, v in headers.items()}
                return self.send(h, status, body, headers)
            return self.send(h, 200, self.latest_json(scenario, sc), {"Content-Type": "application/json"})
        if kind == "download":
            # Like github.com: the asset URL redirects to the file host.
            return self.send(h, 302, b"", {"Location": f"{self.base(scenario)}/blob/{rest}"})
        if kind == "blob":
            return self.serve_file(h, scenario, sc, rest)
        return self.send(h, 404, b"")

    def latest_json(self, scenario, sc):
        tag = sc.get("tag", NEW)
        if tag == "CURRENT":
            tag = self.current
        omit = set(self._resolve(sc.get("omit", [])))
        names = [n for n in list(self.release.files) + ["SHA256SUMS", "SHA256SUMS.sig"] if n not in omit]
        assets = [{"name": n, "browser_download_url": f"{self.base(scenario)}/download/{n}", "size": 1} for n in names]
        return json.dumps({"tag_name": f"v{tag}", "name": f"Snowfall {tag}", "draft": False, "prerelease": False,
                           "html_url": f"https://github.invalid/tequrity/Snowfall/releases/tag/v{tag}",
                           "assets": assets}).encode()

    def serve_file(self, h, scenario, sc, name):
        if name in self._resolve(sc.get("missing", [])):
            return self.send(h, 404, b"Not Found")
        if name == "SHA256SUMS":
            return self.send(h, 200, self.release.sums)
        if name == "SHA256SUMS.sig":
            mode = sc.get("sig", "good")
            with self.lock:
                n = self.sig_requests[scenario] = self.sig_requests.get(scenario, 0) + 1
            good = mode == "good" or (mode == "swap" and n == 1)
            return self.send(h, 200, self.release.sig_good if good else self.release.sig_rogue)
        if name not in self.release.files:
            return self.send(h, 404, b"Not Found")
        body = self.release.files[name]
        if name in self._resolve([sc.get("tamper", "")]):
            body = body + b"\n# tampered after signing\n"
        if name in self._resolve([sc.get("truncate", "")]):
            h.send_response(200)
            h.send_header("Content-Length", str(len(body)))
            h.end_headers()
            h.wfile.write(body[: len(body) // 2])
            h.wfile.flush()
            h.close_connection = True
            return
        return self.send(h, 200, body)

    @staticmethod
    def send(h, status, body, headers=None):
        h.send_response(status)
        for k, v in (headers or {}).items():
            h.send_header(k, v)
        h.send_header("Content-Length", str(len(body)))
        h.end_headers()
        h.wfile.write(body)


# --- Helpers ------------------------------------------------------------------------------------------------------

def sh(cmd, check=True, **kw):
    r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, **kw)
    if check and r.returncode != 0:
        raise RuntimeError(f"{' '.join(map(str, cmd))} failed ({r.returncode}):\n{r.stdout[-3000:]}")
    return r.stdout


def write(path, data, mode=None):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data if isinstance(data, bytes) else data.encode())
    if mode is not None:
        os.chmod(path, mode)


def read(path):
    with open(path, "rb") as f:
        return f.read()


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def new_version_program(log):
    """The program of the new version: tells its version, records `install-user` (args and AppImage variables)."""
    return f"""#!/bin/sh
# Snowfall {NEW} stand-in (updater e2e test)
case "$1" in
  --version|version) echo "snowfall {NEW}" ;;
  install-user)
    {{ echo "args=$*"; echo "APPIMAGE=${{APPIMAGE-<unset>}}"; echo "APPDIR=${{APPDIR-<unset>}}"; \\
       echo "ARGV0=${{ARGV0-<unset>}}"; echo "OWD=${{OWD-<unset>}}"; }} > "{log}"
    [ -z "$SNOWFALL_E2E_FAIL_INSTALL_USER" ] || exit 1 ;;
esac
exit 0
"""


class Failure(Exception):
    pass


def expect(cond, message):
    if not cond:
        raise Failure(message)


class Suite:
    def __init__(self, args):
        self.args = args
        self.work = os.path.abspath(args.work)
        self.build = os.path.abspath(args.build)
        self.snowfall = os.path.join(self.build, "bin", "snowfall")
        self.sigtool = os.path.join(self.build, "bin", "snowfall-e2e-sigtool")
        self.current = args.version
        self.results = []
        os.makedirs(self.work, exist_ok=True)
        self.trusted_pub = sh([self.sigtool, "keygen", f"{self.work}/trusted.key"]).strip()
        sh([self.sigtool, "keygen", f"{self.work}/rogue.key"])
        self.fakebin = f"{self.work}/fakebin"
        self.pkexec_log = f"{self.work}/pkexec.log"
        write(f"{self.fakebin}/pkexec", """#!/bin/sh
# pkexec stand-in (updater e2e test, root container): records the command line, then runs it, or fails like a
# cancelled password prompt when SNOWFALL_E2E_PKEXEC_EXIT says so.
log=${SNOWFALL_E2E_PKEXEC_LOG:?}
printf '%s\\n' "pkexec" "$@" > "$log"
[ -z "$SNOWFALL_E2E_PKEXEC_EXIT" ] || exit "$SNOWFALL_E2E_PKEXEC_EXIT"
exec "$@"
""", 0o755)

    # The release: real files for this install kind, small stand-ins for all others, signed SHA256SUMS.
    def make_release(self, package_name, package_bytes):
        files = {n: f"stand-in for {n}\n".encode() for n in all_assets(NEW)}
        files[package_name] = package_bytes
        sums = "".join(f"{sha256(b)}  {n}\n" for n, b in sorted(files.items())).encode()
        write(f"{self.work}/release/SHA256SUMS", sums)
        good = sh([self.sigtool, "sign", f"{self.work}/trusted.key", f"{self.work}/release/SHA256SUMS"]).encode()
        rogue = sh([self.sigtool, "sign", f"{self.work}/rogue.key", f"{self.work}/release/SHA256SUMS"]).encode()
        self.server = FakeGitHub(Release(files, sums, good, rogue), self.current, package_name)

    def home(self, name, settings=None):
        home = f"{self.work}/cases/{name}"
        shutil.rmtree(home, ignore_errors=True)
        os.makedirs(f"{home}/.config", exist_ok=True)
        os.makedirs(f"{home}/tmp", exist_ok=True)
        os.makedirs(f"{home}/runtime", mode=0o700, exist_ok=True)
        lines = {"Density": "2.5", "FallSpeed": "0.7", "WindStrength": "0.3", "Theme": "1", "CheckUpdates": "true",
                 "AutoInstallUpdates": "false"}
        lines.update(settings or {})
        write(f"{home}/.config/snowfallrc", "[General]\n" + "".join(f"{k}={v}\n" for k, v in lines.items()))
        return home

    @staticmethod
    def settings(home):
        out = {}
        for line in read(f"{home}/.config/snowfallrc").decode().splitlines():
            if "=" in line:
                k, v = line.split("=", 1)
                out[k] = v
        return out

    def run(self, home, action, scenario, extra_env=None, timeout=120):
        env = {
            "PATH": f"{self.fakebin}:{os.environ.get('PATH', '/usr/bin:/bin')}",
            "HOME": home,
            "XDG_CONFIG_HOME": f"{home}/.config",
            "XDG_DATA_HOME": f"{home}/.local/share",
            "XDG_CACHE_HOME": f"{home}/.cache",
            "XDG_RUNTIME_DIR": f"{home}/runtime",
            "TMPDIR": f"{home}/tmp",
            "LANG": "C.UTF-8",
            "QT_QPA_PLATFORM": "offscreen",
            "DBUS_SESSION_BUS_ADDRESS": "unix:path=/nonexistent",
            "SNOWFALL_ENGINE": "kwin-effect",
            "SNOWFALL_UPDATE_URL": self.server.api(scenario) if scenario else "http://127.0.0.1:9/closed/releases/latest",
            "SNOWFALL_TEST_RELEASE_KEY": self.trusted_pub,
            "SNOWFALL_E2E_PKEXEC_LOG": self.pkexec_log,
        }
        env.update(extra_env or {})
        env = {k: v for k, v in env.items() if v is not None}
        if os.path.exists(self.pkexec_log):
            os.remove(self.pkexec_log)
        self.server.reset()
        started = time.monotonic()
        try:
            p = subprocess.run([self.snowfall, "update-e2e", action, str(timeout)], env=env, stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, text=True, timeout=timeout + 30)
        except subprocess.TimeoutExpired as e:
            raise Failure(f"snowfall did not finish in {timeout + 30} s:\n{(e.stdout or '')[-2000:]}")
        took = time.monotonic() - started
        write(f"{home}/output.log", p.stdout)
        lines = [l for l in p.stdout.splitlines() if l.startswith("E2E-RESULT ")]
        expect(p.returncode == 0 and lines, f"snowfall update-e2e exited {p.returncode} (crash?):\n{p.stdout[-2500:]}")
        r = json.loads(lines[-1][len("E2E-RESULT "):])
        r["seconds"] = took
        r["names"] = [e["event"] for e in r["events"]]
        r["log"] = p.stdout
        return r

    def pkexec_call(self):
        return read(self.pkexec_log).decode().splitlines() if os.path.exists(self.pkexec_log) else None

    def case(self, name, fn):
        try:
            fn()
            self.results.append((name, None))
            print(f"ok - {name}", flush=True)
        except Failure as e:
            self.results.append((name, str(e)))
            print(f"not ok - {name}\n    " + str(e).replace("\n", "\n    "), flush=True)
        except Exception:  # a broken harness is a failure too, with its trace
            self.results.append((name, traceback.format_exc()))
            print(f"not ok - {name}\n    " + traceback.format_exc().replace("\n", "\n    "), flush=True)

    def finish(self):
        failed = [n for n, e in self.results if e]
        print(f"# {len(self.results) - len(failed)}/{len(self.results)} passed" + (f"; failed: {', '.join(failed)}" if failed else ""))
        return 1 if failed else 0


# --- Expectations shared by the suites ----------------------------------------------------------------------------

def available(r, package=None, installable=True):
    ev = [e for e in r["events"] if e["event"] == "available"]
    expect(len(ev) == 1, f"expected one 'available', got {r['names']} (state: {r['state']!r})")
    e = ev[0]
    expect(e["version"] == NEW, f"offered version {e['version']!r}, expected {NEW}")
    expect(e["installable"] == installable, f"installable={e['installable']} (reason: {e['reason']!r}), expected {installable}")
    if package is not None:
        expect(e["package"] == package, f"picked {e['package']!r}, expected {package!r}")
    return e


def page_only(r, reason_part):
    e = available(r, installable=False)
    expect(reason_part in e["reason"], f"reason {e['reason']!r} does not say {reason_part!r}")
    expect(r["button"] == f"Download {NEW}…", f"button {r['button']!r}, expected 'Download {NEW}…'")
    expect(reason_part in r["state"], f"status line {r['state']!r} does not show the reason")
    expect("installStarted" not in r["names"] and "installed" not in r["names"], f"installed anyway: {r['names']}")


def failed_with(r, *parts):
    ev = [e for e in r["events"] if e["event"] == "failed"]
    expect(ev, f"expected 'failed', got {r['names']} (state {r['state']!r})")
    for part in parts:
        expect(part in ev[-1]["error"], f"error {ev[-1]['error']!r} does not say {part!r}")
    expect(r["state"] == ev[-1]["error"], f"status line {r['state']!r} is not the error")
    expect("installed" not in r["names"], f"installed anyway: {r['names']}")
    return ev[-1]["error"]


def clean_message(text):
    # A person reads this: no URLs, no Qt/HTTP jargon.
    for bad in ("http://", "https://", "127.0.0.1", "server replied", "Error transferring", "Operation canceled"):
        expect(bad not in text, f"message {text!r} contains {bad!r}")


# --- AppImage suite (also all install-kind independent cases) -----------------------------------------------------

def appimage_suite(s):
    asset = f"Snowfall-{NEW}-x86_64.AppImage"
    new_bytes = new_version_program(f"{s.work}/install-user.log").encode()
    s.make_release(asset, new_bytes)
    old_bytes = f"#!/bin/sh\necho 'snowfall {s.current}'\n".encode()

    def place(home, name=None):
        apps = f"{home}/Applications"
        path = f"{apps}/{name or f'Snowfall-{s.current}-x86_64.AppImage'}"
        write(path, old_bytes, 0o755)
        return path

    def env(path, **more):
        e = {"APPIMAGE": path, "APPDIR": "/tmp/.mount_SnowfaOld", "ARGV0": path, "OWD": os.path.dirname(path)}
        e.update(more)
        return e

    def leftovers(home):
        return [f for f in os.listdir(f"{home}/Applications") if f.endswith(".part")]

    def user_installed(home):
        write(f"{home}/.local/share/snowfall/install-manifest", f"#version {s.current}\n")
        write(f"{home}/.local/lib/qt6/plugins/kwin/effects/plugins/snowfall.so", b"old effect")

    def check_picks_the_appimage():
        home = s.home("check")
        old = place(home)
        r = s.run(home, "check", "good", env(old))
        available(r, package=asset)
        expect(r["button"] == f"Update to {NEW}", f"button {r['button']!r}")
        expect(r["state"] == f"Version {NEW} is available.", f"status {r['state']!r}")
        expect(not s.server.fetched("blob", asset), "the check downloaded the AppImage itself")
        expect(s.server.fetched("blob", "SHA256SUMS.sig"), "the check did not verify the signature")
        expect(read(old) == old_bytes, "the check touched the AppImage")

    def install_versioned_name():
        home = s.home("install-versioned")
        old = place(home)
        before = s.settings(home)
        r = s.run(home, "install", "good", env(old))
        available(r, package=asset)
        expect(r["names"][-1] == "installed", f"events {r['names']}, state {r['state']!r}")
        expect(r["state"] == f"Updated to {NEW}. Reopen this window to see the new version.", f"status {r['state']!r}")
        new = f"{home}/Applications/{asset}"
        expect(os.path.isfile(new) and read(new) == new_bytes, "the new AppImage is not in place")
        expect(os.stat(new).st_mode & stat.S_IXUSR, "the new AppImage is not executable")
        expect(not os.path.exists(old), "the old AppImage is still there")
        expect(not leftovers(home), f"left behind: {leftovers(home)}")
        out = sh([new, "--version"]).strip()
        expect(out == f"snowfall {NEW}", f"the new file says {out!r}")
        after = s.settings(home)
        changed = {k: (v, after.get(k)) for k, v in before.items() if after.get(k) != v}
        expect(not changed, f"settings changed by the update: {changed}")
        expect(not os.path.exists(f"{s.work}/install-user.log"), "install-user ran without a home-folder install")

    def install_plain_name():
        home = s.home("install-plain")
        old = place(home, "Snowfall.AppImage")
        r = s.run(home, "install", "good", env(old))
        expect(r["names"][-1] == "installed", f"events {r['names']}, state {r['state']!r}")
        expect(read(old) == new_bytes, "Snowfall.AppImage was not replaced in place")
        expect(sorted(os.listdir(f"{home}/Applications")) == ["Snowfall.AppImage"], f"files: {os.listdir(f'{home}/Applications')}")

    def install_reruns_install_user():
        home = s.home("install-user")
        user_installed(home)
        old = place(home)
        log = f"{s.work}/install-user.log"
        if os.path.exists(log):
            os.remove(log)
        r = s.run(home, "install", "good", env(old))
        expect(r["names"][-1] == "installed", f"events {r['names']}, state {r['state']!r}")
        new = f"{home}/Applications/{asset}"
        expect(os.path.exists(log), "install-user was not run from the new file")
        got = dict(l.split("=", 1) for l in read(log).decode().splitlines())
        want = {"args": "install-user --yes", "APPIMAGE": new, "APPDIR": "<unset>", "ARGV0": "<unset>", "OWD": "<unset>"}
        expect(got == want, f"install-user ran with {got}, expected {want}")
        expect(not os.path.exists(old), "the old AppImage is still there")

    def failing_install_user_keeps_old():
        home = s.home("install-user-fails")
        user_installed(home)
        old = place(home)
        r = s.run(home, "install", "good", env(old, SNOWFALL_E2E_FAIL_INSTALL_USER="1"))
        failed_with(r, "install-user")
        expect(read(old) == old_bytes, "the old AppImage was removed or changed although install-user failed")
        expect(read(f"{home}/Applications/{asset}") == new_bytes, "the new AppImage is missing")

    def auto_installs_silently():
        home = s.home("auto-on", {"AutoInstallUpdates": "true"})
        old = place(home)
        r = s.run(home, "auto", "good", env(old))
        expect("click" not in r["names"], "the test clicked")
        expect(r["names"][-1] == "installed" and "available" in r["names"], f"events {r['names']}, state {r['state']!r}")
        expect(r["state"] == f"Snowfall updated to {NEW}", f"status {r['state']!r}")
        expect(read(f"{home}/Applications/{asset}") == new_bytes and not os.path.exists(old), "not replaced")

    def auto_off_only_announces():
        home = s.home("auto-off")
        old = place(home)
        r = s.run(home, "auto", "good", env(old))
        available(r, package=asset)
        expect(r["names"] == ["available"], f"events {r['names']}")
        expect(read(old) == old_bytes and not os.path.exists(f"{home}/Applications/{asset}"), "installed although auto is off")

    def auto_on_unsigned_does_nothing():
        home = s.home("auto-rogue", {"AutoInstallUpdates": "true"})
        old = place(home)
        r = s.run(home, "auto", "rogue", env(old))
        page_only(r, "signature is not valid")
        expect(read(old) == old_bytes, "the AppImage changed")
        expect(not s.server.fetched("blob", asset), "downloaded the AppImage of a badly signed release")

    def tampered_refused():
        home = s.home("tampered")
        old = place(home)
        r = s.run(home, "install", "tampered", env(old))
        available(r, package=asset)  # the signature is fine: SHA256SUMS was not touched, the file was
        failed_with(r, "checksum mismatch", "Nothing was installed")
        expect(read(old) == old_bytes, "the old AppImage changed")
        expect(sorted(os.listdir(f"{home}/Applications")) == [os.path.basename(old)], f"files: {os.listdir(f'{home}/Applications')}")
        expect(r["buttonEnabled"], "the Update button stays disabled after the failure")

    def rogue_signature_page_only():
        home = s.home("rogue")
        old = place(home)
        r = s.run(home, "install", "rogue", env(old))
        page_only(r, "signature is not valid")
        expect("click" not in r["names"], "offered an install")
        expect(not s.server.fetched("blob", asset), "downloaded the AppImage")
        expect(read(old) == old_bytes, "the AppImage changed")

    def unsigned_page_only():
        home = s.home("nosig")
        old = place(home)
        r = s.run(home, "install", "nosig", env(old))
        page_only(r, "not signed")
        expect(not s.server.fetched("blob", asset), "downloaded the AppImage")

    def no_checksums_page_only():
        home = s.home("nosums")
        old = place(home)
        r = s.run(home, "install", "nosums", env(old))
        page_only(r, "not signed")

    def missing_signature_file_page_only():
        home = s.home("sig404")
        old = place(home)
        r = s.run(home, "install", "sig404", env(old))
        page_only(r, "Could not download the release signature")
        expect(read(old) == old_bytes, "the AppImage changed")

    def signature_swapped_after_check_refused():
        home = s.home("swap")
        old = place(home)
        r = s.run(home, "install", "swap", env(old))
        available(r, package=asset)
        failed_with(r, "signature check failed", "Nothing was installed")
        expect(read(old) == old_bytes, "the old AppImage changed")
        expect(not leftovers(home) and not os.path.exists(f"{home}/Applications/{asset}"), "files left behind")

    def broken_download_keeps_old():
        for scenario in ("pkg404", "truncate"):
            home = s.home(f"download-{scenario}")
            old = place(home)
            r = s.run(home, "install", scenario, env(old))
            failed_with(r, "Could not download the update")
            expect(read(old) == old_bytes, f"{scenario}: the old AppImage changed")
            expect(sorted(os.listdir(f"{home}/Applications")) == [os.path.basename(old)], f"{scenario}: files: {os.listdir(f'{home}/Applications')}")

    def read_only_folder_page_only():
        home = s.home("readonly")
        old = place(home)
        os.chmod(f"{home}/Applications", 0o555)
        try:
            r = s.run(home, "install", "good", env(old))
        finally:
            os.chmod(f"{home}/Applications", 0o755)
        page_only(r, "not writable")

    def same_and_older_are_up_to_date():
        for scenario in ("same", "older"):
            home = s.home(f"uptodate-{scenario}", {"AutoInstallUpdates": "true"})
            old = place(home)
            for action in ("check", "auto"):
                r = s.run(home, action, scenario, env(old))
                expect(r["names"] == ["upToDate"], f"{scenario}/{action}: events {r['names']}")
                expect(r["state"] == "You have the latest version.", f"{scenario}/{action}: status {r['state']!r}")
                expect(r["button"] == "", f"{scenario}/{action}: button {r['button']!r} shown")
            expect(read(old) == old_bytes, f"{scenario}: the AppImage changed")

    def rate_limit_is_explained():
        for scenario in ("ratelimit", "toomany"):
            home = s.home(scenario)
            r = s.run(home, "check", scenario, env(place(home)))
            msg = failed_with(r, "Could not check for updates")
            expect("GitHub" in msg and "later" in msg, f"{scenario}: {msg!r} does not explain the limit")
            expect("(after " in msg, f"{scenario}: {msg!r} does not say when to try again (the answer tells)")
            clean_message(msg)

    def server_error_and_garbage():
        home = s.home("servererror")
        r = s.run(home, "check", "servererror", env(place(home)))
        clean_message(failed_with(r, "Could not check for updates"))
        home = s.home("garbage")
        r = s.run(home, "check", "garbage", env(place(home)))
        failed_with(r, "unexpected answer from GitHub")

    def connection_refused():
        home = s.home("refused")
        r = s.run(home, "check", None, env(place(home)))
        clean_message(failed_with(r, "Could not check for updates"))

    def server_never_answers():
        home = s.home("hang")
        r = s.run(home, "check", "hang", env(place(home), SNOWFALL_TEST_UPDATE_TIMEOUT_MS="2000"), timeout=25)
        msg = failed_with(r, "Could not check for updates")
        clean_message(msg)
        expect(r["seconds"] < 15, f"took {r['seconds']:.1f} s with a 2 s timeout")

    for name, fn in [
        ("appimage: the check offers the AppImage of the release and verifies the signature", check_picks_the_appimage),
        ("appimage: a versioned file is replaced under the new name, runs, settings kept", install_versioned_name),
        ("appimage: Snowfall.AppImage is replaced in place", install_plain_name),
        ("appimage: install-user --yes is re-run from the new file with its own AppImage variables", install_reruns_install_user),
        ("appimage: a failing install-user keeps the old file", failing_install_user_keeps_old),
        ("appimage: AutoInstallUpdates installs after the daily check without a click", auto_installs_silently),
        ("appimage: AutoInstallUpdates off only announces", auto_off_only_announces),
        ("appimage: AutoInstallUpdates never installs a badly signed release", auto_on_unsigned_does_nothing),
        ("a file that does not match SHA256SUMS is refused, the old file is intact", tampered_refused),
        ("a signature by another key: only the release page", rogue_signature_page_only),
        ("a release without SHA256SUMS.sig: only the release page", unsigned_page_only),
        ("a release without SHA256SUMS: only the release page", no_checksums_page_only),
        ("an unreachable SHA256SUMS.sig: only the release page", missing_signature_file_page_only),
        ("a signature replaced between check and install is refused", signature_swapped_after_check_refused),
        ("a missing or broken-off download keeps the old file", broken_download_keeps_old),
        ("a read-only AppImage folder: only the release page", read_only_folder_page_only),
        ("the same or an older version: no update offered", same_and_older_are_up_to_date),
        ("GitHub's rate limit (403/429): a clear message", rate_limit_is_explained),
        ("a server error or a non-JSON answer: a clear message", server_error_and_garbage),
        ("no server: a clear message", connection_refused),
        ("a server that never answers: a clear message after the timeout", server_never_answers),
    ]:
        s.case(name, fn)


# --- Package suite ------------------------------------------------------------------------------------------------

class Packager:
    """Builds minimal Snowfall packages of the container's own format: /usr/bin/snowfall only."""

    def __init__(self, s, osr):
        self.s = s
        self.id = osr.get("ID", "")
        self.dir = f"{s.work}/pkgbuild"

    def build(self, version, payload, name):
        out = f"{self.dir}/{version}"
        shutil.rmtree(out, ignore_errors=True)
        os.makedirs(out)
        write(f"{out}/payload", payload, 0o755)
        if self.id in ("debian", "ubuntu"):
            root = f"{out}/root"
            write(f"{root}/usr/bin/snowfall", payload, 0o755)
            write(f"{root}/DEBIAN/control", f"Package: snowfall\nVersion: {version}\nArchitecture: amd64\n"
                  "Maintainer: Snowfall e2e <e2e@example.invalid>\nDescription: Snowfall updater e2e test package\n")
            sh(["dpkg-deb", "--root-owner-group", "-Zgzip", "--build", root, f"{out}/{name}"])
        elif self.id in ("fedora", "opensuse-tumbleweed"):
            write(f"{out}/snowfall.spec", f"""Name: snowfall
Version: {version}
Release: 1
Summary: Snowfall updater e2e test package
License: none
AutoReqProv: no
%global debug_package %{{nil}}
%global __os_install_post %{{nil}}
%description
Snowfall updater e2e test package.
%install
install -Dm755 {out}/payload %{{buildroot}}/usr/bin/snowfall
%files
/usr/bin/snowfall
""")
            sh(["rpmbuild", "-bb", "--define", f"_topdir {out}/top", f"{out}/snowfall.spec"])
            shutil.copy(f"{out}/top/RPMS/x86_64/snowfall-{version}-1.x86_64.rpm", f"{out}/{name}")
        elif self.id == "arch":
            write(f"{out}/PKGBUILD", f"""pkgname=snowfall
pkgver={version}
pkgrel=1
pkgdesc='Snowfall updater e2e test package'
arch=(x86_64)
license=(custom)
options=(!strip !debug)
package() {{ install -Dm755 "$startdir/payload" "$pkgdir/usr/bin/snowfall"; }}
""")
            uid = os.environ.get("HOST_UID", "65534")
            gid = os.environ.get("HOST_GID", "65534")
            os.chown(out, int(uid), int(gid))
            sh(["setpriv", f"--reuid={uid}", f"--regid={gid}", "--clear-groups", "env", "HOME=/tmp",
                "makepkg", "--noconfirm", "--noprogressbar", "--nodeps"], cwd=out)
            built = f"{out}/snowfall-{version}-1-x86_64.pkg.tar.zst"
            if built != f"{out}/{name}":
                shutil.copy(built, f"{out}/{name}")
        else:
            raise SystemExit(f"e2e: cannot build packages on {self.id}")
        return f"{out}/{name}"

    def install_old(self, path):
        if self.id in ("debian", "ubuntu"):
            sh(["dpkg", "-i", path])
        elif self.id in ("fedora", "opensuse-tumbleweed"):
            sh(["rpm", "-U", "--oldpackage", "--replacepkgs", path])
        else:
            sh(["pacman", "-U", "--noconfirm", path])

    def installed_version(self):
        if self.id in ("debian", "ubuntu"):
            return sh(["dpkg-query", "-W", "-f", "${Version}", "snowfall"], check=False).strip()
        if self.id in ("fedora", "opensuse-tumbleweed"):
            return sh(["rpm", "-q", "--qf", "%{VERSION}", "snowfall"], check=False).strip()
        out = sh(["pacman", "-Q", "snowfall"], check=False).split()
        return out[1].rsplit("-", 1)[0] if len(out) == 2 else ""


def package_suite(s):
    osr = os_release()
    asset, command = expected_package(osr, NEW)
    old_name, _ = expected_package(osr, s.current)
    pk = Packager(s, osr)
    # The old package carries this test build itself as /usr/bin/snowfall: the program finds out from its package
    # database that it is a package, exactly as an installed copy does.
    old_pkg = pk.build(s.current, read(s.snowfall), old_name)
    new_bytes = new_version_program("/dev/null").encode()
    new_pkg = pk.build(NEW, new_bytes, asset)
    s.make_release(asset, read(new_pkg))
    s.snowfall = "/usr/bin/snowfall"
    pk.install_old(old_pkg)

    def still_old():
        v = pk.installed_version()
        expect(v.startswith(s.current), f"installed version is {v!r}, expected the old {s.current}")
        expect(read("/usr/bin/snowfall") != new_bytes, "/usr/bin/snowfall was replaced")

    def check_picks_the_distribution_package():
        home = s.home("pkg-check")
        r = s.run(home, "check", "good")
        available(r, package=asset)
        expect(r["button"] == f"Update to {NEW}", f"button {r['button']!r}")
        expect(not s.server.fetched("blob", asset), "the check downloaded the package")

    def auto_only_notifies():
        home = s.home("pkg-auto", {"AutoInstallUpdates": "true"})
        r = s.run(home, "auto", "good")
        available(r, package=asset)
        expect(r["names"] == ["available"], f"events {r['names']} (state {r['state']!r})")
        expect(r["state"] == f"Version {NEW} is available.", f"status {r['state']!r}")
        expect(r["button"] == f"Update to {NEW}" and r["buttonEnabled"], f"button {r['button']!r}")
        expect(s.pkexec_call() is None, f"pkexec ran: {s.pkexec_call()}")
        expect(not s.server.fetched("blob", asset), "the package was downloaded")
        still_old()

    def tampered_never_reaches_pkexec():
        home = s.home("pkg-tampered")
        r = s.run(home, "install", "tampered")
        failed_with(r, "checksum mismatch")
        expect(s.pkexec_call() is None, f"pkexec ran: {s.pkexec_call()}")
        still_old()

    def swapped_signature_never_reaches_pkexec():
        home = s.home("pkg-swap")
        r = s.run(home, "install", "swap")
        failed_with(r, "signature check failed")
        expect(s.pkexec_call() is None, f"pkexec ran: {s.pkexec_call()}")
        still_old()

    def rogue_signature_page_only():
        home = s.home("pkg-rogue")
        r = s.run(home, "install", "rogue")
        page_only(r, "signature is not valid")
        expect(s.pkexec_call() is None, f"pkexec ran: {s.pkexec_call()}")
        still_old()

    def cancelled_password_prompt():
        home = s.home("pkg-cancel")
        r = s.run(home, "install", "good", {"SNOWFALL_E2E_PKEXEC_EXIT": "126"})
        failed_with(r, "The update was cancelled.")
        expect(s.pkexec_call() is not None, "pkexec was not asked")
        still_old()

    def failing_package_manager():
        home = s.home("pkg-fails")
        r = s.run(home, "install", "good", {"SNOWFALL_E2E_PKEXEC_EXIT": "100"})
        failed_with(r, f"{command[1]} exit code 100")
        still_old()

    def install_runs_the_package_manager():
        home = s.home("pkg-install")
        before = s.settings(home)
        r = s.run(home, "install", "good", timeout=600)
        expect(r["names"][-1] == "installed", f"events {r['names']}, state {r['state']!r}\n{r['log'][-2500:]}")
        call = s.pkexec_call()
        want = command + [f"{home}/tmp/snowfall-update/{asset}"]
        expect(call == want, f"pkexec ran {call}, expected {want}")
        v = pk.installed_version()
        expect(v.startswith(NEW), f"installed version is {v!r}, expected {NEW}")
        out = sh(["/usr/bin/snowfall", "--version"]).strip()
        expect(out == f"snowfall {NEW}", f"the new program says {out!r}")
        after = s.settings(home)
        changed = {k: (v, after.get(k)) for k, v in before.items() if after.get(k) != v}
        expect(not changed, f"settings changed by the update: {changed}")
        expect(r["state"] == f"Updated to {NEW}. Reopen this window to see the new version.", f"status {r['state']!r}")

    for name, fn in [
        (f"{osr.get('ID')}: the check offers {asset}", check_picks_the_distribution_package),
        (f"{osr.get('ID')}: AutoInstallUpdates only announces (pkexec needs a password)", auto_only_notifies),
        (f"{osr.get('ID')}: a tampered package never reaches pkexec", tampered_never_reaches_pkexec),
        (f"{osr.get('ID')}: a signature replaced after the check never reaches pkexec", swapped_signature_never_reaches_pkexec),
        (f"{osr.get('ID')}: a badly signed release offers only the page", rogue_signature_page_only),
        (f"{osr.get('ID')}: a cancelled password prompt is reported, nothing changes", cancelled_password_prompt),
        (f"{osr.get('ID')}: a failing package manager is reported, nothing changes", failing_package_manager),
        (f"{osr.get('ID')}: Update runs `{' '.join(command)} <file>` and the new version is installed", install_runs_the_package_manager),
    ]:
        s.case(name, fn)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--suite", choices=["package", "appimage"], required=True)
    ap.add_argument("--build", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--version", required=True)
    s = Suite(ap.parse_args())
    if s.args.suite == "appimage":
        if os.geteuid() == 0:
            raise SystemExit("e2e: the AppImage suite runs as an ordinary user (root can write everywhere)")
        appimage_suite(s)
    else:
        if os.geteuid() != 0:
            raise SystemExit("e2e: the package suite runs as root (pkexec stand-in)")
        package_suite(s)
    return s.finish()


if __name__ == "__main__":
    sys.exit(main())
