#!/usr/bin/env python3
"""Host-side HTTP soak test runner for Info Orbs.

Cycles widgets & visualizers, exercises WebPortal pages, logs heap/CPU/RSSI/latency
trends to build/soak_log.jsonl, and automatically detects & decodes any ESP32 panic
backtrace against build/elf_archive/<elf_sha>.elf using xtensa-esp32-elf-addr2line.

Examples:
    python scripts/soak_test.py --host 192.168.3.5
    python scripts/soak_test.py --host 192.168.3.5 --interval 6 --duration 3600
    python scripts/soak_test.py --host 192.168.3.5 --api-key YOUR_KEY
"""

import argparse
import base64
import datetime
import json
import os
import shutil
import subprocess
import sys
import time
import urllib.error
import urllib.request


REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ELF_ARCHIVE_DIR = os.path.join(REPO_ROOT, "build", "elf_archive")
DEFAULT_LOG_PATH = os.path.join(REPO_ROOT, "build", "soak_log.jsonl")


def find_addr2line():
    exe = "xtensa-esp32-elf-addr2line.exe" if os.name == "nt" else "xtensa-esp32-elf-addr2line"
    in_path = shutil.which(exe)
    if in_path:
        return in_path
    pio_bin = os.path.join(
        os.path.expanduser("~"),
        ".platformio",
        "packages",
        "toolchain-xtensa-esp32",
        "bin",
        exe,
    )
    return pio_bin if os.path.isfile(pio_bin) else None


def decode_backtrace(elf_sha, bt_str):
    if not elf_sha or not bt_str:
        return None
    elf_path = os.path.join(ELF_ARCHIVE_DIR, f"{elf_sha}.elf")
    if not os.path.isfile(elf_path):
        return f"(ELF not found in archive: {elf_path})"
    a2l = find_addr2line()
    if not a2l:
        return "(xtensa-esp32-elf-addr2line not found)"
    addrs = [a for a in bt_str.split() if a.startswith("0x")]
    if not addrs:
        return None
    try:
        out = subprocess.check_output(
            [a2l, "-pfiaC", "-e", elf_path] + addrs,
            stderr=subprocess.STDOUT,
            text=True,
            timeout=15,
        )
        return out.strip()
    except Exception as exc:
        return f"(addr2line failed: {exc})"


class OrbsClient:
    def __init__(self, host, api_key="", user="", password="", timeout=8.0):
        self.base = host if host.startswith("http") else f"http://{host}"
        self.base = self.base.rstrip("/")
        self.timeout = timeout
        self.headers = {}
        if api_key:
            self.headers["X-API-Key"] = api_key
        elif user or password:
            token = base64.b64encode(f"{user}:{password}".encode()).decode()
            self.headers["Authorization"] = f"Basic {token}"

    def request(self, path, method="GET"):
        req = urllib.request.Request(self.base + path, headers=self.headers, method=method)
        t0 = time.monotonic()
        with urllib.request.urlopen(req, timeout=self.timeout) as resp:
            body = resp.read()
            ms = int((time.monotonic() - t0) * 1000)
            return resp.status, body, ms

    def get(self, path):
        return self.request(path, "GET")

    def get_json(self, path):
        status, body, ms = self.request(path, "GET")
        return status, json.loads(body.decode("utf-8", errors="replace")), ms

    def post_json(self, path):
        status, body, ms = self.request(path, "POST")
        return status, json.loads(body.decode("utf-8", errors="replace")), ms


def fmt_ts():
    return datetime.datetime.now().strftime("%H:%M:%S")


def main():
    parser = argparse.ArgumentParser(description="HTTP soak test runner for Info Orbs")
    parser.add_argument("--host", default="192.168.3.5", help="Device IP or hostname")
    parser.add_argument("--interval", type=float, default=8.0, help="Seconds between widget switches (default: 8)")
    parser.add_argument("--duration", type=float, default=0.0, help="Total seconds to run (0 = until Ctrl+C)")
    parser.add_argument("--api-key", default="", help="Optional X-API-Key header")
    parser.add_argument("--user", default="", help="Optional HTTP Basic Auth username")
    parser.add_argument("--password", default="", help="Optional HTTP Basic Auth password")
    parser.add_argument("--log", default=DEFAULT_LOG_PATH, help="JSONL output log path")
    parser.add_argument("--no-pages", action="store_true", help="Skip periodic /buttons and /diagnostics HTML fetches")
    args = parser.parse_args()

    os.makedirs(os.path.dirname(os.path.abspath(args.log)), exist_ok=True)
    client = OrbsClient(args.host, args.api_key, args.user, args.password)

    print(f"[{fmt_ts()}] Info Orbs HTTP Soak Test -> {client.base} (interval={args.interval}s, duration={args.duration or 'infinite'}s)")
    print(f"[{fmt_ts()}] Logging telemetry to {args.log}")

    start_ts = time.monotonic()
    last_boot = None
    step = 0
    errors = 0
    panics_seen = 0
    min_heap_seen = None

    def log_event(obj):
        obj["ts"] = datetime.datetime.now().isoformat(timespec="seconds")
        with open(args.log, "a", encoding="utf-8") as f:
            f.write(json.dumps(obj) + "\n")

    try:
        while True:
            if args.duration > 0 and (time.monotonic() - start_ts) >= args.duration:
                break

            step += 1
            active_widget = "?"
            try:
                # 1. Switch to next widget via simulated Right Short press
                _, btn_data, btn_ms = client.post_json("/button?name=right&state=short")
                active_widget = btn_data.get("active_widget", "?")

                # When landing on Ambient, also press Middle Short to exercise visualizers
                if active_widget == "Ambient":
                    time.sleep(0.5)
                    client.post_json("/button?name=middle&state=short")

                # 2. Every 3rd step, also exercise WebPortal HTML streaming endpoints
                page_ms = None
                if not args.no_pages and (step % 3 == 0):
                    ep = "/buttons" if (step % 6 == 0) else "/diagnostics"
                    _, page_body, page_ms = client.get(ep)
                    if len(page_body) == 0:
                        print(f"[{fmt_ts()}] WARN: {ep} returned 0 bytes!")

                # 3. Poll /diagnostics.json to track heap, CPU, RSSI, and detect reboots/panics
                _, diag, diag_ms = client.get_json("/diagnostics.json")
                heap = diag.get("heap", {})
                cpu = diag.get("cpu", {})
                wifi = diag.get("wifi", {})
                free_heap = heap.get("free", 0)
                min_free = heap.get("min_free", 0)
                max_blk = heap.get("largest_block", 0)
                if free_heap and (min_heap_seen is None or free_heap < min_heap_seen):
                    min_heap_seen = free_heap

                hist = diag.get("reboot_history") or []
                cur_boot = hist[0].get("boot") if hist else None
                elf_sha = diag.get("elf_sha", "")

                record = {
                    "step": step,
                    "widget": active_widget,
                    "btn_ms": btn_ms,
                    "diag_ms": diag_ms,
                    "page_ms": page_ms,
                    "boot": cur_boot,
                    "uptime_s": diag.get("uptime_s"),
                    "free_heap": free_heap,
                    "min_free": min_free,
                    "max_blk": max_blk,
                    "cpu_c0": cpu.get("core0"),
                    "cpu_c1": cpu.get("core1"),
                    "rssi": wifi.get("rssi"),
                }
                log_event(record)

                print(
                    f"[{fmt_ts()}] #{step:04d} -> {active_widget:<13s} "
                    f"btn={btn_ms:4d}ms diag={diag_ms:4d}ms "
                    f"heap={free_heap//1024:3d}K(min {min_free//1024:2d}K blk {max_blk//1024:2d}K) "
                    f"cpu={cpu.get('core0',0):2d}/{cpu.get('core1',0):2d}% rssi={wifi.get('rssi',0)}dBm boot=#{cur_boot}"
                )

                # Detect reboot / panic!
                if last_boot is not None and cur_boot is not None and cur_boot > last_boot:
                    entry = hist[0]
                    reason = entry.get("reason", "UNKNOWN")
                    print("=" * 72)
                    print(f"[{fmt_ts()}] !!! REBOOT DETECTED: Boot #{last_boot} -> #{cur_boot} ({reason}) !!!")
                    print(json.dumps(entry, indent=2))
                    if reason in ("PANIC", "INT_WDT", "TASK_WDT", "WDT"):
                        panics_seen += 1
                    decoded = decode_backtrace(entry.get("elf_sha") or elf_sha, entry.get("panic_bt", ""))
                    if decoded:
                        print("--- DECODED BACKTRACE ---")
                        print(decoded)
                        log_event({"event": "reboot", "entry": entry, "decoded_bt": decoded})
                    else:
                        log_event({"event": "reboot", "entry": entry})
                    print("=" * 72)
                if cur_boot is not None:
                    last_boot = cur_boot

            except (urllib.error.URLError, TimeoutError, OSError, ValueError) as exc:
                errors += 1
                print(f"[{fmt_ts()}] #{step:04d} HTTP error ({errors}): {exc}")
                log_event({"step": step, "error": str(exc)})

            time.sleep(args.interval)
    except KeyboardInterrupt:
        pass

    elapsed = int(time.monotonic() - start_ts)
    print(
        f"\n[{fmt_ts()}] Soak finished: elapsed={elapsed}s steps={step} "
        f"http_errors={errors} panics={panics_seen} min_heap={min_heap_seen}"
    )
    return 1 if panics_seen > 0 else 0


if __name__ == "__main__":
    sys.exit(main())
