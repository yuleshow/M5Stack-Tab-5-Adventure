#!/usr/bin/env python3
"""
Mac Stats Server — Companion for M5Stack Tab5 System Monitor

Collects macOS system statistics and serves them as JSON over HTTP.
The Tab5 polls this server every second to render a live dashboard.

Usage:
    pip install psutil
    python mac_stats_server.py

Options:
    --port PORT        HTTP port (default: 5555)
    --interval SECS    Collection interval (default: 1.0)
"""

import argparse
import json
import os
import platform
import re
import socket
import subprocess
import threading
import time
from http.server import HTTPServer, BaseHTTPRequestHandler

import psutil


class StatsCollector:
    """Periodically samples system metrics and stores the latest snapshot."""

    def __init__(self, interval: float = 1.0):
        self.interval = interval
        self._lock = threading.Lock()
        self._data: dict = {}
        self._prev_net = psutil.net_io_counters()
        self._prev_disk_io = psutil.disk_io_counters()
        self._prev_time = time.time()
        self._running = False
        self._thread = None

        # Static info (queried once at startup)
        self._cpu_name = self._query_cpu_name()
        self._gpu_name = self._query_gpu_name()
        self._gpu_usage = -1.0

        # Prime psutil's internal CPU tracker (first call always returns 0)
        psutil.cpu_percent(percpu=True)

    # ── lifecycle ────────────────────────────────────────────

    def start(self):
        self._running = True
        self._thread = threading.Thread(target=self._run, daemon=True)
        self._thread.start()

    def stop(self):
        self._running = False
        if self._thread:
            self._thread.join(timeout=3)

    @property
    def data(self) -> dict:
        with self._lock:
            return self._data.copy()

    # ── collection loop ──────────────────────────────────────

    def _run(self):
        while self._running:
            try:
                self._sample()
            except Exception as exc:
                print(f"[collector] error: {exc}")
            time.sleep(self.interval)

    def _sample(self):
        now = time.time()
        dt = max(now - self._prev_time, 0.001)

        # ── CPU ──
        per_core = psutil.cpu_percent(percpu=True)
        overall = sum(per_core) / len(per_core) if per_core else 0.0
        freq = psutil.cpu_freq()

        # ── Memory ──
        vm = psutil.virtual_memory()
        sw = psutil.swap_memory()

        # ── GPU ──
        self._gpu_usage = self._query_gpu_usage()

        # ── Disk ──
        # On macOS APFS, "/" is a small read-only system volume.
        # The real usage is on /System/Volumes/Data.
        disk_path = "/System/Volumes/Data" if platform.system() == "Darwin" else "/"
        du = psutil.disk_usage(disk_path)
        try:
            dio = psutil.disk_io_counters()
            rd_speed = max(0, (dio.read_bytes - self._prev_disk_io.read_bytes) / dt)
            wr_speed = max(0, (dio.write_bytes - self._prev_disk_io.write_bytes) / dt)
            self._prev_disk_io = dio
        except Exception:
            rd_speed = wr_speed = 0.0

        # ── Network ──
        try:
            nio = psutil.net_io_counters()
            up_speed = max(0, (nio.bytes_sent - self._prev_net.bytes_sent) / dt)
            dn_speed = max(0, (nio.bytes_recv - self._prev_net.bytes_recv) / dt)
            self._prev_net = nio
        except Exception:
            up_speed = dn_speed = 0.0
            nio = self._prev_net

        # ── Battery ──
        bat = psutil.sensors_battery()

        # ── Sensors (best-effort) ──
        temps = self._query_temperatures()
        fans = self._query_fans()

        # ── System ──
        load1, load5, load15 = os.getloadavg()
        proc_count = len(psutil.pids())

        self._prev_time = now

        result = {
            "hostname": platform.node().split(".")[0],
            "os": f"macOS {platform.mac_ver()[0]}",
            "uptime": int(now - psutil.boot_time()),
            "load_avg": [round(load1, 2), round(load5, 2), round(load15, 2)],
            "process_count": proc_count,
            "cpu": {
                "name": self._cpu_name,
                "usage": round(overall, 1),
                "per_core": [round(c, 1) for c in per_core],
                "cores": psutil.cpu_count(logical=True),
                "physical_cores": psutil.cpu_count(logical=False),
                "frequency": round(freq.current) if freq else 0,
            },
            "memory": {
                "total": vm.total,
                "used": vm.used,
                "available": vm.available,
                "percent": round(vm.percent, 1),
                "swap_total": sw.total,
                "swap_used": sw.used,
            },
            "gpu": {
                "name": self._gpu_name,
                "usage": self._gpu_usage,
            },
            "disk": {
                "total": du.total,
                "used": du.used,
                "free": du.free,
                "percent": round(du.percent, 1),
                "read_speed": round(rd_speed),
                "write_speed": round(wr_speed),
            },
            "network": {
                "upload_speed": round(up_speed),
                "download_speed": round(dn_speed),
                "bytes_sent": nio.bytes_sent,
                "bytes_recv": nio.bytes_recv,
            },
            "battery": {
                "percent": round(bat.percent, 1) if bat else -1,
                "charging": bool(bat.power_plugged) if bat else False,
                "secs_left": bat.secsleft if bat else -1,
            },
            "sensors": {
                "temperatures": temps,
                "fans": fans,
            },
        }

        with self._lock:
            self._data = result

    # ── macOS-specific queries ───────────────────────────────

    @staticmethod
    def _query_cpu_name() -> str:
        try:
            r = subprocess.run(
                ["sysctl", "-n", "machdep.cpu.brand_string"],
                capture_output=True, text=True, timeout=5,
            )
            if r.returncode == 0 and r.stdout.strip():
                return r.stdout.strip()
        except Exception:
            pass
        return platform.processor() or "Unknown CPU"

    @staticmethod
    def _query_gpu_name() -> str:
        try:
            r = subprocess.run(
                ["system_profiler", "SPDisplaysDataType", "-json"],
                capture_output=True, text=True, timeout=10,
            )
            info = json.loads(r.stdout)
            for item in info.get("SPDisplaysDataType", []):
                name = item.get("sppci_model")
                if name:
                    return name
        except Exception:
            pass
        return "Unknown GPU"

    @staticmethod
    def _query_gpu_usage() -> float:
        """Query GPU utilization via IOAccelerator (no sudo required)."""
        try:
            r = subprocess.run(
                ["ioreg", "-r", "-d", "1", "-w", "0", "-c", "IOAccelerator"],
                capture_output=True, text=True, timeout=5,
            )
            m = re.search(r'"Device Utilization %"=(\d+)', r.stdout)
            if m:
                return float(m.group(1))
        except Exception:
            pass
        return -1.0

    @staticmethod
    def _query_temperatures() -> list:
        temps = []
        # Try osx-cpu-temp (install: brew install osx-cpu-temp)
        try:
            r = subprocess.run(
                ["osx-cpu-temp"], capture_output=True, text=True, timeout=3,
            )
            if r.returncode == 0:
                raw = r.stdout.strip().replace("\u00b0C", "").replace("°C", "").strip()
                temps.append({"name": "CPU", "value": round(float(raw), 1)})
        except FileNotFoundError:
            pass
        except (ValueError, Exception):
            pass
        return temps

    @staticmethod
    def _query_fans() -> list:
        # Fan data is difficult to get on macOS without third-party tools.
        # Could be extended with iStats (gem install iStats) or smcFanControl.
        return []


# ── HTTP handler ─────────────────────────────────────────────


class StatsHandler(BaseHTTPRequestHandler):
    """Serves the latest stats snapshot as JSON."""

    collector: StatsCollector

    def do_GET(self):
        if self.path == "/stats":
            body = json.dumps(self.collector.data).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Access-Control-Allow-Origin", "*")
            self.end_headers()
            self.wfile.write(body)
        elif self.path == "/":
            html = (
                b"<html><body>"
                b"<h2>Mac Stats Server</h2>"
                b"<p>GET <a href='/stats'>/stats</a> for live JSON data.</p>"
                b"</body></html>"
            )
            self.send_response(200)
            self.send_header("Content-Type", "text/html")
            self.send_header("Content-Length", str(len(html)))
            self.end_headers()
            self.wfile.write(html)
        else:
            self.send_response(404)
            self.end_headers()

    def log_message(self, fmt, *args):
        pass  # suppress default per-request logging


# ── helpers ──────────────────────────────────────────────────


def local_ip() -> str:
    """Return the machine's LAN IP address."""
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("8.8.8.8", 80))
        addr = s.getsockname()[0]
        s.close()
        return addr
    except Exception:
        return "127.0.0.1"


# ── main ─────────────────────────────────────────────────────


def main():
    ap = argparse.ArgumentParser(description="Mac Stats Server for M5Stack Tab5")
    ap.add_argument("--port", type=int, default=5555, help="HTTP port (default: 5555)")
    ap.add_argument(
        "--interval", type=float, default=1.0, help="Collection interval in seconds"
    )
    args = ap.parse_args()

    collector = StatsCollector(interval=args.interval)
    collector.start()

    StatsHandler.collector = collector
    server = HTTPServer(("0.0.0.0", args.port), StatsHandler)

    ip = local_ip()
    url = f"http://{ip}:{args.port}/stats"
    print()
    print("  ┌───────────────────────────────────────────────┐")
    print("  │         Mac Stats Server · Running            │")
    print("  ├───────────────────────────────────────────────┤")
    print(f"  │  Stats URL: {url}")
    print("  │                                               │")
    print("  │  Set STATS_URL in your Tab5 firmware to the   │")
    print("  │  URL shown above, then flash and reboot.      │")
    print("  └───────────────────────────────────────────────┘")
    print()

    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nStopping...")
        collector.stop()
        server.server_close()


if __name__ == "__main__":
    main()
