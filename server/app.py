"""Standalone local web dashboard for a BP *engineering demonstration*.

All simulated values and results are labeled. No physical cuff is controlled.
Set BP_API_TOKEN environment variable before using outside a trusted LAN.
"""
import asyncio
import math
import os
import sqlite3
import time
from collections import deque
from datetime import datetime
from pathlib import Path
from typing import Optional

from fastapi import FastAPI, Header, HTTPException, WebSocket, WebSocketDisconnect
from fastapi.responses import FileResponse
from pydantic import BaseModel, Field

BASE = Path(__file__).resolve().parent
DB = Path(os.environ.get("BP_DB_PATH", str(BASE / "bp_data.sqlite3")))
API_TOKEN = os.environ.get("BP_API_TOKEN", "bp-local-demo-token")
pressure_offset: float = float(os.environ.get("BP_PRESSURE_OFFSET", "30.0"))
latest_raw_pressure: Optional[float] = None
app = FastAPI(title="BP Monitor - LOCAL DEMO", version="0.1.0")
clients: set[WebSocket] = set()
samples = deque(maxlen=500)
latest: Optional[dict] = None
demo_task: Optional[asyncio.Task] = None


def init_db():
    DB.parent.mkdir(parents=True, exist_ok=True)
    with sqlite3.connect(DB) as conn:
        conn.execute("""CREATE TABLE IF NOT EXISTS measurements (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            created_at TEXT NOT NULL,
            device_id TEXT NOT NULL,
            sys_mmhg INTEGER NOT NULL,
            dia_mmhg INTEGER NOT NULL,
            pulse_bpm INTEGER NOT NULL,
            demo INTEGER NOT NULL
        )""")


init_db()


class PressureSample(BaseModel):
    device_id: str = Field(min_length=1, max_length=64)
    t_ms: int = Field(ge=0)
    pressure_mmhg: float = Field(ge=-100, le=400)
    demo: bool = True


class Measurement(BaseModel):
    device_id: str = Field(min_length=1, max_length=64)
    sys_mmhg: int = Field(ge=0, le=300)
    dia_mmhg: int = Field(ge=0, le=300)
    pulse_bpm: int = Field(ge=0, le=250)
    demo: bool = True


def require_token(header_value: Optional[str]):
    if header_value != API_TOKEN:
        raise HTTPException(status_code=401, detail="Invalid X-API-Key")


async def broadcast(message: dict):
    bad = []
    for client in list(clients):
        try:
            await client.send_json(message)
        except Exception:
            bad.append(client)
    for client in bad:
        clients.discard(client)


cycle_buffers: dict[str, list[dict]] = {}
cycle_active: dict[str, bool] = {}
cycle_idle_tasks: dict[str, asyncio.Task] = {}


def estimate_bp_from_cycle(buf: list[dict]) -> Optional[tuple[int, int, int]]:
    """Estimate (SYS, DIA, Pulse) from a cuff inflation/deflation pressure curve.

    Uses oscillometric characteristic ratios (0.55 for SYS, 0.80 for DIA)
    around the peak oscillation (MAP) during deflation. Educational/demo estimation.
    """
    if len(buf) < 6:
        return None
    pressures = [max(0.0, float(x["pressure_mmhg"])) for x in buf]
    times = [int(x["t_ms"]) for x in buf]
    peak_idx = max(range(len(pressures)), key=lambda i: pressures[i])
    peak_p = pressures[peak_idx]
    if peak_p < 60.0:
        return None

    # Keep interior deflation points above final fast-release tail
    defl_pairs = [
        (pressures[i], times[i])
        for i in range(peak_idx, len(pressures))
        if pressures[i] >= 35.0
    ]
    if len(defl_pairs) < 4:
        map_p = peak_p * 0.72
        sys_mmhg = int(round(max(60.0, min(250.0, map_p * 1.28))))
        dia_mmhg = int(round(max(40.0, min(sys_mmhg - 15, map_p * 0.78))))
        return sys_mmhg, dia_mmhg, 75

    defl_p = [x[0] for x in defl_pairs]
    defl_t = [x[1] for x in defl_pairs]

    # Detrend interior deflation points using symmetric neighbors to avoid slope artifacts
    osc = [0.0] * len(defl_p)
    for i in range(1, len(defl_p) - 1):
        baseline = 0.5 * (defl_p[i - 1] + defl_p[i + 1])
        osc[i] = abs(defl_p[i] - baseline)

    max_osc_idx = max(range(1, len(osc) - 1), key=lambda i: osc[i])
    max_osc = osc[max_osc_idx]
    map_p = defl_p[max_osc_idx]

    if max_osc > 0.3:
        sys_thresh = max_osc * 0.55
        dia_thresh = max_osc * 0.80
        sys_candidates = [defl_p[i] for i in range(1, max_osc_idx + 1) if osc[i] >= sys_thresh]
        dia_candidates = [defl_p[i] for i in range(max_osc_idx, len(defl_p) - 1) if osc[i] >= dia_thresh]
        sys_raw = max(sys_candidates) if sys_candidates else map_p * 1.28
        dia_raw = min(dia_candidates) if dia_candidates else map_p * 0.78
        sys_est = max(map_p * 1.12, min(peak_p, map_p * 1.45, sys_raw))
        dia_est = max(40.0, min(map_p * 0.88, max(map_p * 0.62, dia_raw)))
    else:
        map_p = peak_p * 0.72
        sys_est = map_p * 1.28
        dia_est = map_p * 0.78

    sys_mmhg = int(round(max(60.0, min(260.0, sys_est))))
    dia_mmhg = int(round(max(40.0, min(sys_mmhg - 15, dia_est))))

    peak_times = [
        defl_t[i] for i in range(1, len(osc) - 1)
        if osc[i] > osc[i - 1] and osc[i] >= osc[i + 1] and osc[i] > max_osc * 0.25
    ]
    intervals = [
        peak_times[i] - peak_times[i - 1]
        for i in range(1, len(peak_times))
        if 330 <= (peak_times[i] - peak_times[i - 1]) <= 1500
    ]
    if intervals:
        avg_ms = sum(intervals) / len(intervals)
        pulse_bpm = int(round(max(45.0, min(180.0, 60000.0 / avg_ms))))
    else:
        pulse_bpm = 75

    return sys_mmhg, dia_mmhg, pulse_bpm


async def finalize_cycle(dev: str):
    buf = cycle_buffers.get(dev, [])
    cycle_active[dev] = False
    cycle_buffers[dev] = []
    task = cycle_idle_tasks.pop(dev, None)
    if task and task is not asyncio.current_task() and not task.done():
        task.cancel()
    if len(buf) < 6:
        return None
    est = estimate_bp_from_cycle(buf)
    if est is None:
        return None
    sys_mmhg, dia_mmhg, pulse_bpm = est
    result_row = save_result(Measurement(
        device_id=dev,
        sys_mmhg=sys_mmhg,
        dia_mmhg=dia_mmhg,
        pulse_bpm=pulse_bpm,
        demo=False,
    ))
    await broadcast({"kind": "result", "data": result_row})
    return result_row


async def _idle_finalize(dev: str):
    try:
        await asyncio.sleep(3.0)
        if cycle_active.get(dev):
            await finalize_cycle(dev)
    except asyncio.CancelledError:
        pass


async def receive_sample(sample: PressureSample):
    global latest, latest_raw_pressure
    row = sample.model_dump()
    if not sample.demo:
        latest_raw_pressure = float(sample.pressure_mmhg)
        calibrated = round(latest_raw_pressure + pressure_offset, 2)
        row["pressure_mmhg"] = max(0.0, calibrated)
    row["received_at"] = datetime.now().strftime("%H:%M:%S")
    latest = row
    samples.append(row)
    await broadcast({"kind": "pressure", "data": row})
    return row


def save_result(result: Measurement):
    row = result.model_dump()
    row["created_at"] = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    with sqlite3.connect(DB) as conn:
        cur = conn.execute(
            """INSERT INTO measurements
               (created_at, device_id, sys_mmhg, dia_mmhg, pulse_bpm, demo)
               VALUES (?,?,?,?,?,?)""",
            (row["created_at"], row["device_id"], row["sys_mmhg"],
             row["dia_mmhg"], row["pulse_bpm"], int(row["demo"])),
        )
        row["id"] = cur.lastrowid
    return row


def get_history(limit=20):
    with sqlite3.connect(DB) as conn:
        conn.row_factory = sqlite3.Row
        return [dict(row) for row in conn.execute(
            "SELECT * FROM measurements ORDER BY id DESC LIMIT ?", (limit,)
        ).fetchall()]


@app.get("/")
async def home():
    return FileResponse(BASE / "static" / "index.html")


@app.get("/api/state")
async def state():
    return {
        "latest": latest,
        "recent_samples": list(samples)[-120:],
        "history": get_history(),
        "demo_running": demo_task is not None and not demo_task.done(),
    }


@app.get("/api/history")
async def history():
    return {"measurements": get_history(50)}


@app.post("/api/pressure")
async def pressure(sample: PressureSample, x_api_key: Optional[str] = Header(None)):
    require_token(x_api_key)
    global demo_task
    # An external sender takes precedence over the server's built-in demo.
    if demo_task and not demo_task.done():
        demo_task.cancel()
        demo_task = None
    await receive_sample(sample)
    return {"ok": True, "mode": "simulated" if sample.demo else "sensor"}


@app.post("/api/result")
async def result(item: Measurement, x_api_key: Optional[str] = Header(None)):
    require_token(x_api_key)
    row = save_result(item)
    await broadcast({"kind": "result", "data": row})
    return {"ok": True, "id": row["id"]}


async def demo_generator():
    """Demo UI/transport only. No real SYS/DIA algorithm implemented."""
    started = time.monotonic()
    try:
        while True:
            elapsed = time.monotonic() - started
            if elapsed >= 29:
                break
            if elapsed < 6:
                p = (elapsed / 6) * 160
            elif elapsed < 26:
                p = 160 - 6 * (elapsed - 6)
                p += 1.4 * math.sin(2 * math.pi * 1.2 * elapsed)
            else:
                p = 0.0
            await receive_sample(PressureSample(
                device_id="SERVER_SIMULATOR", t_ms=int(elapsed * 1000),
                pressure_mmhg=max(p, 0.0), demo=True
            ))
            await asyncio.sleep(0.25)
        row = save_result(Measurement(device_id="SERVER_SIMULATOR",
                                      sys_mmhg=120, dia_mmhg=80,
                                      pulse_bpm=72, demo=True))
        await broadcast({"kind": "result", "data": row})
    except asyncio.CancelledError:
        pass
    finally:
        await broadcast({"kind": "demo_finished"})


@app.post("/api/tare")
async def tare_pressure():
    global pressure_offset
    if latest_raw_pressure is not None:
        pressure_offset = round(-latest_raw_pressure, 2)
    return {"ok": True, "pressure_offset": pressure_offset}


@app.post("/api/demo/start")
async def start_demo():
    global demo_task
    if demo_task is None or demo_task.done():
        demo_task = asyncio.create_task(demo_generator())
    return {"ok": True, "demo_running": True}


@app.post("/api/demo/stop")
async def stop_demo():
    global demo_task
    if demo_task and not demo_task.done():
        demo_task.cancel()
    demo_task = None
    return {"ok": True, "demo_running": False}


@app.websocket("/ws")
async def ws_endpoint(ws: WebSocket):
    await ws.accept()
    clients.add(ws)
    try:
        await ws.send_json({"kind": "hello", "latest": latest})
        while True:
            await ws.receive_text()
    except WebSocketDisconnect:
        pass
    finally:
        clients.discard(ws)
