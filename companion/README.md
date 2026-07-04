# Mac Stats Companion

A lightweight Python HTTP server that exposes your Mac's system
statistics as JSON.  The M5Stack Tab5 polls this endpoint every
second to render a live dashboard.

## Quick Start

```bash
cd companion
pip install -r requirements.txt
python mac_stats_server.py
```

The server prints its URL on startup — copy it into the `STATS_URL`
constant at the top of `src/stats_monitor.cpp`, then flash the Tab5.

## What It Reports

| Category | Metrics |
|----------|---------|
| CPU | Overall & per-core usage, frequency, core count, model name |
| Memory | Used / total RAM, swap usage |
| GPU | Model name (usage requires `sudo powermetrics`) |
| Disk | Used / total, read & write throughput |
| Network | Upload & download throughput |
| Battery | Percentage, charging state, time remaining |
| Sensors | CPU temperature (requires `osx-cpu-temp`) |

## Optional Extras

**CPU temperature** — install
[osx-cpu-temp](https://github.com/lavoiesl/osx-cpu-temp):

```bash
brew install osx-cpu-temp
```

The server auto-detects it and adds a temperature reading.

## Options

```
--port PORT        HTTP port (default 5555)
--interval SECS    Collection interval (default 1.0)
```
