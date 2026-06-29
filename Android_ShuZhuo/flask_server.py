from __future__ import annotations

import json
import os
import sys
from datetime import datetime, timedelta, timezone
from typing import Any

from flask import Flask, jsonify, request
from flask_cors import CORS
from flask_sqlalchemy import SQLAlchemy
from sqlalchemy import desc
from werkzeug.security import check_password_hash, generate_password_hash


def env(name: str, default: str) -> str:
    value = os.getenv(name)
    return value if value not in (None, "") else default


app = Flask(__name__)
CORS(app)

DB_HOST = env("MYSQL_HOST", "10.16.30.94")
DB_PORT = env("MYSQL_PORT", "3306")
DB_USER = env("MYSQL_USER", "root")
DB_PASSWORD = env("MYSQL_PASSWORD", "8888oooo")
DB_NAME = env("MYSQL_DB", "shuzhuo")

app.config["SQLALCHEMY_DATABASE_URI"] = (
    f"mysql+pymysql://{DB_USER}:{DB_PASSWORD}@{DB_HOST}:{DB_PORT}/{DB_NAME}"
    "?charset=utf8mb4"
)
app.config["SQLALCHEMY_TRACK_MODIFICATIONS"] = False
app.config["JSON_AS_ASCII"] = False

db = SQLAlchemy(app)

ALERT_TYPE_TEMP_HIGH = "temp_high"
ALERT_TYPE_DISTANCE_NEAR = "distance_near"
ALERT_TYPE_IR_BLOCKED = "ir_blocked_long"
ALERT_STATUS_ACTIVE = "active"
ALERT_STATUS_RESOLVED = "resolved"
DEFAULT_THRESHOLD_VALUES = {
    "temp_high_c": 35.0,
    "hcsr04_near_cm": 60,
    "ir_rest_after_ms": 5000,
}


def now_utc() -> datetime:
    return datetime.utcnow()


def as_naive_utc(dt: datetime) -> datetime:
    """MySQL/SQLAlchemy often use naive UTC; client ISO may be tz-aware. Normalize for arithmetic."""
    if dt.tzinfo is None:
        return dt
    return dt.astimezone(timezone.utc).replace(tzinfo=None)


def ok(data: Any = None, message: str = "ok", status: int = 200):
    return jsonify({"code": 0, "message": message, "data": data}), status


def fail(message: str, status: int = 400):
    return jsonify({"code": -1, "message": message, "data": None}), status


def parse_dt(value: str | None) -> datetime | None:
    if not value:
        return None
    value = value.strip()
    if not value:
        return None
    try:
        if value.endswith("Z"):
            value = value[:-1] + "+00:00"
        return as_naive_utc(datetime.fromisoformat(value))
    except ValueError:
        return None


def clamp_limit(value: Any, default: int = 20, max_value: int = 200) -> int:
    try:
        limit = int(value)
    except (TypeError, ValueError):
        return default
    return max(1, min(limit, max_value))


def required_json(*names: str) -> tuple[dict[str, Any] | None, str | None]:
    payload = request.get_json(silent=True) or {}
    for name in names:
        if payload.get(name) in (None, ""):
            return None, f"missing field: {name}"
    return payload, None


class TimestampMixin:
    created_at = db.Column(db.DateTime, nullable=False, default=now_utc)
    updated_at = db.Column(
        db.DateTime,
        nullable=False,
        default=now_utc,
        onupdate=now_utc,
    )


class User(TimestampMixin, db.Model):
    __tablename__ = "users"

    id = db.Column(db.Integer, primary_key=True)
    username = db.Column(db.String(64), unique=True, nullable=False, index=True)
    password_hash = db.Column(db.String(255), nullable=False)
    display_name = db.Column(db.String(64), nullable=True)
    role = db.Column(db.String(32), nullable=False, default="user")
    is_active = db.Column(db.Boolean, nullable=False, default=True)
    last_login_at = db.Column(db.DateTime, nullable=True)

    def to_dict(self) -> dict[str, Any]:
        return {
            "id": self.id,
            "username": self.username,
            "display_name": self.display_name or self.username,
            "role": self.role,
            "is_active": self.is_active,
            "last_login_at": self.last_login_at.isoformat() if self.last_login_at else None,
            "created_at": self.created_at.isoformat(),
        }


class SensorData(TimestampMixin, db.Model):
    __tablename__ = "sensor_data"

    id = db.Column(db.BigInteger, primary_key=True)
    device_id = db.Column(db.String(64), nullable=False, index=True, default="f103")
    reported_at = db.Column(db.DateTime, nullable=False, default=now_utc, index=True)

    dht_ok = db.Column(db.Boolean, nullable=False, default=False)
    temp_c = db.Column(db.Float, nullable=True)
    rh_pct = db.Column(db.Float, nullable=True)
    ldr_raw = db.Column(db.Integer, nullable=True)
    ldr_pct_inv = db.Column(db.Integer, nullable=True)
    dist_cm = db.Column(db.Integer, nullable=True)
    dist_ok = db.Column(db.Boolean, nullable=False, default=False)
    ir_beam = db.Column(db.Boolean, nullable=False, default=True)
    srv_deg = db.Column(db.Integer, nullable=True)
    extra_json = db.Column(db.Text, nullable=True)

    def to_dict(self) -> dict[str, Any]:
        return {
            "id": self.id,
            "device_id": self.device_id,
            "reported_at": self.reported_at.isoformat(),
            "dht_ok": self.dht_ok,
            "temp_c": self.temp_c,
            "rh_pct": self.rh_pct,
            "ldr_raw": self.ldr_raw,
            "ldr_pct_inv": self.ldr_pct_inv,
            "dist_cm": self.dist_cm,
            "dist_ok": self.dist_ok,
            "ir_beam": self.ir_beam,
            "srv_deg": self.srv_deg,
            "extra_json": json.loads(self.extra_json) if self.extra_json else None,
            "created_at": self.created_at.isoformat(),
        }


class ThresholdRecord(TimestampMixin, db.Model):
    __tablename__ = "threshold_records"

    id = db.Column(db.BigInteger, primary_key=True)
    device_id = db.Column(db.String(64), nullable=False, index=True, default="f103")
    operator_name = db.Column(db.String(64), nullable=True)

    temp_high_c = db.Column(db.Float, nullable=True)
    temp_recover_c = db.Column(db.Float, nullable=True)
    temp_repeat_ms = db.Column(db.BigInteger, nullable=True)
    ir_repeat_ms = db.Column(db.BigInteger, nullable=True)
    ir_rest_after_ms = db.Column(db.BigInteger, nullable=True)
    ir_rest_repeat_ms = db.Column(db.BigInteger, nullable=True)
    sg90_idle_deg = db.Column(db.Integer, nullable=True)
    sg90_alarm_deg = db.Column(db.Integer, nullable=True)
    hcsr04_near_cm = db.Column(db.Integer, nullable=True)
    near_repeat_ms = db.Column(db.BigInteger, nullable=True)
    note = db.Column(db.String(255), nullable=True)

    def to_dict(self) -> dict[str, Any]:
        return {
            "id": self.id,
            "device_id": self.device_id,
            "operator_name": self.operator_name,
            "temp_high_c": self.temp_high_c,
            "temp_recover_c": self.temp_recover_c,
            "temp_repeat_ms": self.temp_repeat_ms,
            "ir_repeat_ms": self.ir_repeat_ms,
            "ir_rest_after_ms": self.ir_rest_after_ms,
            "ir_rest_repeat_ms": self.ir_rest_repeat_ms,
            "sg90_idle_deg": self.sg90_idle_deg,
            "sg90_alarm_deg": self.sg90_alarm_deg,
            "hcsr04_near_cm": self.hcsr04_near_cm,
            "near_repeat_ms": self.near_repeat_ms,
            "note": self.note,
            "created_at": self.created_at.isoformat(),
        }


class OperationLog(TimestampMixin, db.Model):
    __tablename__ = "operation_logs"

    id = db.Column(db.BigInteger, primary_key=True)
    username = db.Column(db.String(64), nullable=True, index=True)
    device_id = db.Column(db.String(64), nullable=True, index=True)
    action = db.Column(db.String(64), nullable=False, index=True)
    detail = db.Column(db.Text, nullable=True)
    source = db.Column(db.String(32), nullable=False, default="android")

    def to_dict(self) -> dict[str, Any]:
        return {
            "id": self.id,
            "username": self.username,
            "device_id": self.device_id,
            "action": self.action,
            "detail": self.detail,
            "source": self.source,
            "created_at": self.created_at.isoformat(),
        }


class AlertRecord(TimestampMixin, db.Model):
    __tablename__ = "alert_records"

    id = db.Column(db.BigInteger, primary_key=True)
    device_id = db.Column(db.String(64), nullable=False, index=True, default="f103")
    alert_type = db.Column(db.String(32), nullable=False, index=True)
    status = db.Column(db.String(16), nullable=False, index=True, default=ALERT_STATUS_ACTIVE)
    title = db.Column(db.String(128), nullable=False)
    detail = db.Column(db.Text, nullable=True)
    triggered_at = db.Column(db.DateTime, nullable=False, default=now_utc, index=True)
    resolved_at = db.Column(db.DateTime, nullable=True, index=True)
    first_sensor_id = db.Column(db.BigInteger, nullable=True, index=True)
    last_sensor_id = db.Column(db.BigInteger, nullable=True, index=True)
    occurrence_count = db.Column(db.Integer, nullable=False, default=1)
    measured_value = db.Column(db.Float, nullable=True)
    threshold_value = db.Column(db.Float, nullable=True)
    extra_json = db.Column(db.Text, nullable=True)

    def to_dict(self) -> dict[str, Any]:
        return {
            "id": self.id,
            "device_id": self.device_id,
            "alert_type": self.alert_type,
            "status": self.status,
            "title": self.title,
            "detail": self.detail,
            "triggered_at": self.triggered_at.isoformat(),
            "resolved_at": self.resolved_at.isoformat() if self.resolved_at else None,
            "first_sensor_id": self.first_sensor_id,
            "last_sensor_id": self.last_sensor_id,
            "occurrence_count": self.occurrence_count,
            "measured_value": self.measured_value,
            "threshold_value": self.threshold_value,
            "extra_json": json.loads(self.extra_json) if self.extra_json else None,
            "created_at": self.created_at.isoformat(),
            "updated_at": self.updated_at.isoformat(),
        }


def add_log(
    action: str,
    username: str | None = None,
    device_id: str | None = None,
    detail: str | None = None,
    source: str = "android",
) -> None:
    db.session.add(
        OperationLog(
            action=action,
            username=username,
            device_id=device_id,
            detail=detail,
            source=source,
        )
    )


def latest_threshold_snapshot(device_id: str) -> dict[str, float]:
    snapshot = dict(DEFAULT_THRESHOLD_VALUES)
    row = (
        ThresholdRecord.query.filter_by(device_id=device_id)
        .order_by(desc(ThresholdRecord.id))
        .first()
    )
    if row:
        if row.temp_high_c is not None:
            snapshot["temp_high_c"] = float(row.temp_high_c)
        if row.hcsr04_near_cm is not None:
            snapshot["hcsr04_near_cm"] = float(row.hcsr04_near_cm)
        if row.ir_rest_after_ms is not None:
            snapshot["ir_rest_after_ms"] = float(row.ir_rest_after_ms)
    return snapshot


def estimate_ir_block_ms(device_id: str, current: SensorData) -> int | None:
    if current.ir_beam:
        return 0

    cur_at = as_naive_utc(current.reported_at)
    last_clear = (
        SensorData.query.filter_by(device_id=device_id, ir_beam=True)
        .filter(SensorData.reported_at < cur_at)
        .order_by(desc(SensorData.reported_at), desc(SensorData.id))
        .first()
    )
    if not last_clear:
        return None
    delta = cur_at - as_naive_utc(last_clear.reported_at)
    return max(0, int(delta.total_seconds() * 1000))


def build_alert_payloads(row: SensorData, thresholds: dict[str, float]) -> dict[str, dict[str, Any]]:
    payloads: dict[str, dict[str, Any]] = {}

    temp_high = thresholds["temp_high_c"]
    payloads[ALERT_TYPE_TEMP_HIGH] = {
        "triggered": bool(row.dht_ok and row.temp_c is not None and row.temp_c >= temp_high),
        "title": "High temperature alert",
        "detail": None
        if row.temp_c is None
        else f"temperature {row.temp_c:.1f}C >= threshold {temp_high:.1f}C",
        "measured_value": float(row.temp_c) if row.temp_c is not None else None,
        "threshold_value": float(temp_high),
        "extra": {"temp_c": row.temp_c},
    }

    near_cm = thresholds["hcsr04_near_cm"]
    payloads[ALERT_TYPE_DISTANCE_NEAR] = {
        "triggered": bool(row.dist_ok and row.dist_cm is not None and row.dist_cm < near_cm),
        "title": "Distance too near alert",
        "detail": None
        if row.dist_cm is None
        else f"distance {row.dist_cm}cm < threshold {int(near_cm)}cm",
        "measured_value": float(row.dist_cm) if row.dist_cm is not None else None,
        "threshold_value": float(near_cm),
        "extra": {"dist_cm": row.dist_cm},
    }

    blocked_ms = estimate_ir_block_ms(row.device_id, row)
    ir_after_ms = thresholds["ir_rest_after_ms"]
    payloads[ALERT_TYPE_IR_BLOCKED] = {
        "triggered": bool(
            not row.ir_beam and blocked_ms is not None and blocked_ms >= int(ir_after_ms)
        ),
        "title": "IR blocked too long alert",
        "detail": None
        if blocked_ms is None
        else f"blocked about {blocked_ms}ms >= threshold {int(ir_after_ms)}ms",
        "measured_value": float(blocked_ms) if blocked_ms is not None else None,
        "threshold_value": float(ir_after_ms),
        "extra": {"ir_block_ms": blocked_ms, "ir_beam": row.ir_beam},
    }

    return payloads


def sync_alerts_for_telemetry(row: SensorData) -> None:
    thresholds = latest_threshold_snapshot(row.device_id)
    active_rows = {
        item.alert_type: item
        for item in AlertRecord.query.filter_by(
            device_id=row.device_id,
            status=ALERT_STATUS_ACTIVE,
        ).all()
    }

    for alert_type, payload in build_alert_payloads(row, thresholds).items():
        active = active_rows.get(alert_type)
        if payload["triggered"]:
            detail = payload["detail"] or payload["title"]
            extra_json = json.dumps(payload["extra"], ensure_ascii=False)
            if active:
                active.last_sensor_id = row.id
                active.occurrence_count += 1
                active.detail = detail
                active.measured_value = payload["measured_value"]
                active.threshold_value = payload["threshold_value"]
                active.extra_json = extra_json
            else:
                db.session.add(
                    AlertRecord(
                        device_id=row.device_id,
                        alert_type=alert_type,
                        status=ALERT_STATUS_ACTIVE,
                        title=payload["title"],
                        detail=detail,
                        triggered_at=row.reported_at,
                        first_sensor_id=row.id,
                        last_sensor_id=row.id,
                        occurrence_count=1,
                        measured_value=payload["measured_value"],
                        threshold_value=payload["threshold_value"],
                        extra_json=extra_json,
                    )
                )
                add_log(
                    "alert_open",
                    device_id=row.device_id,
                    detail=f"{alert_type}: {detail}",
                    source="server",
                )
        elif active:
            active.status = ALERT_STATUS_RESOLVED
            active.resolved_at = row.reported_at
            active.last_sensor_id = row.id
            add_log(
                "alert_resolved",
                device_id=row.device_id,
                detail=f"{alert_type} resolved at {row.reported_at.isoformat()}",
                source="server",
            )


@app.get("/api/health")
def health():
    return ok(
        {
            "service": "shuzhuo-flask",
            "db": DB_NAME,
            "time": now_utc().isoformat(),
        }
    )


@app.post("/api/auth/register")
def register():
    payload, error = required_json("username", "password")
    if error:
        return fail(error)

    username = str(payload["username"]).strip()
    password = str(payload["password"])
    display_name = str(payload.get("display_name") or username).strip()

    if len(username) < 3:
        return fail("username must be at least 3 characters")
    if len(password) < 6:
        return fail("password must be at least 6 characters")
    if User.query.filter_by(username=username).first():
        return fail("username already exists", 409)

    user = User(
        username=username,
        display_name=display_name,
        password_hash=generate_password_hash(password),
    )
    db.session.add(user)
    add_log("register", username=username, detail="user registered", source="server")
    db.session.commit()
    return ok(user.to_dict(), "register success", 201)


@app.post("/api/auth/login")
def login():
    payload, error = required_json("username", "password")
    if error:
        return fail(error)

    username = str(payload["username"]).strip()
    password = str(payload["password"])
    user = User.query.filter_by(username=username).first()
    if not user or not check_password_hash(user.password_hash, password):
        return fail("invalid username or password", 401)
    if not user.is_active:
        return fail("user is disabled", 403)

    user.last_login_at = now_utc()
    add_log("login", username=username, detail="user login", source="server")
    db.session.commit()
    return ok(user.to_dict(), "login success")


@app.get("/api/users")
def list_users():
    limit = clamp_limit(request.args.get("limit"), default=50, max_value=200)
    users = User.query.order_by(desc(User.id)).limit(limit).all()
    return ok([item.to_dict() for item in users])


@app.post("/api/telemetry")
def create_telemetry():
    payload = request.get_json(silent=True) or {}
    device_id = str(payload.get("device_id") or "f103").strip()

    reported_at = as_naive_utc(parse_dt(payload.get("reported_at")) or now_utc())

    known_keys = {
        "device_id",
        "reported_at",
        "dht_ok",
        "temp_c",
        "rh_pct",
        "ldr_raw",
        "ldr_pct_inv",
        "dist_cm",
        "dist_ok",
        "ir_beam",
        "srv_deg",
    }
    extra = {k: v for k, v in payload.items() if k not in known_keys}

    row = SensorData(
        device_id=device_id,
        reported_at=reported_at,
        dht_ok=bool(payload.get("dht_ok", False)),
        temp_c=payload.get("temp_c"),
        rh_pct=payload.get("rh_pct"),
        ldr_raw=payload.get("ldr_raw"),
        ldr_pct_inv=payload.get("ldr_pct_inv"),
        dist_cm=payload.get("dist_cm"),
        dist_ok=bool(payload.get("dist_ok", False)),
        ir_beam=bool(payload.get("ir_beam", True)),
        srv_deg=payload.get("srv_deg"),
        extra_json=json.dumps(extra, ensure_ascii=False) if extra else None,
    )
    db.session.add(row)
    db.session.flush()
    sync_alerts_for_telemetry(row)
    add_log(
        "telemetry_ingest",
        device_id=device_id,
        detail=f"telemetry stored, temp={payload.get('temp_c')}, dist={payload.get('dist_cm')}",
        source="device",
    )
    db.session.commit()
    return ok(row.to_dict(), "telemetry stored", 201)


@app.get("/api/telemetry/latest")
def latest_telemetry():
    device_id = str(request.args.get("device_id") or "f103").strip()
    limit = clamp_limit(request.args.get("limit"), default=20, max_value=200)
    rows = (
        SensorData.query.filter_by(device_id=device_id)
        .order_by(desc(SensorData.reported_at), desc(SensorData.id))
        .limit(limit)
        .all()
    )
    return ok([item.to_dict() for item in rows])


def _fmt_iso_utc_z(dt: datetime) -> str:
    """Naive DB datetimes are treated as UTC for JSON."""
    return dt.strftime("%Y-%m-%dT%H:%M:%SZ")


def _summarize_blocked_samples(blocked_rows: list[SensorData]) -> dict[str, Any]:
    temps = [r.temp_c for r in blocked_rows if r.dht_ok and r.temp_c is not None]
    rhs = [r.rh_pct for r in blocked_rows if r.dht_ok and r.rh_pct is not None]
    dists = [r.dist_cm for r in blocked_rows if r.dist_ok and r.dist_cm is not None]
    last_deg = blocked_rows[-1].srv_deg
    out: dict[str, Any] = {
        "sample_count": len(blocked_rows),
        "servo_deg_last": last_deg,
    }
    if temps:
        out["temp_avg_c"] = round(sum(temps) / len(temps), 2)
        out["temp_max_c"] = round(max(temps), 2)
    else:
        out["temp_avg_c"] = None
        out["temp_max_c"] = None
    if rhs:
        out["rh_avg_pct"] = round(sum(rhs) / len(rhs), 2)
    else:
        out["rh_avg_pct"] = None
    if dists:
        out["dist_min_cm"] = int(min(dists))
        out["dist_max_cm"] = int(max(dists))
    else:
        out["dist_min_cm"] = None
        out["dist_max_cm"] = None
    return out


@app.get("/api/telemetry/ir_blocked_sessions")
def ir_blocked_sessions():
    """Group consecutive ir_beam=False rows as 'desk in use' (IR blocked) sessions.

    ir_beam=True means beam clear (desk open / not blocking); False means blocked.
    Each session: start at first blocked sample, end at first clear sample after it.
    Aggregates (avg temp, etc.) use only blocked samples.
    """
    device_id = str(request.args.get("device_id") or "f103").strip()
    try:
        hours = int(request.args.get("hours") or 168)
    except (TypeError, ValueError):
        hours = 168
    hours = max(1, min(hours, 24 * 31))
    limit = clamp_limit(request.args.get("limit"), default=1200, max_value=5000)

    since = datetime.utcnow() - timedelta(hours=hours)
    rows = (
        SensorData.query.filter_by(device_id=device_id)
        .filter(SensorData.reported_at >= since)
        .order_by(desc(SensorData.reported_at), desc(SensorData.id))
        .limit(limit)
        .all()
    )
    rows.reverse()

    sessions_out: list[dict[str, Any]] = []
    blocked_buf: list[SensorData] = []

    for r in rows:
        beam_clear = bool(r.ir_beam)
        if not beam_clear:
            blocked_buf.append(r)
        else:
            if not blocked_buf:
                continue
            start_dt = as_naive_utc(blocked_buf[0].reported_at)
            end_dt = as_naive_utc(r.reported_at)
            dur_ms = max(0, int((end_dt - start_dt).total_seconds() * 1000))
            item = {
                "started_at": _fmt_iso_utc_z(start_dt),
                "ended_at": _fmt_iso_utc_z(end_dt),
                "duration_ms": dur_ms,
                "ongoing": False,
            }
            item.update(_summarize_blocked_samples(blocked_buf))
            sessions_out.append(item)
            blocked_buf = []

    if blocked_buf:
        start_dt = as_naive_utc(blocked_buf[0].reported_at)
        end_dt = as_naive_utc(blocked_buf[-1].reported_at)
        dur_ms = max(0, int((end_dt - start_dt).total_seconds() * 1000))
        item = {
            "started_at": _fmt_iso_utc_z(start_dt),
            "ended_at": None,
            "duration_ms": dur_ms,
            "ongoing": True,
        }
        item.update(_summarize_blocked_samples(blocked_buf))
        sessions_out.append(item)

    sessions_out.reverse()
    return ok(sessions_out)


@app.post("/api/thresholds")
def save_thresholds():
    payload = request.get_json(silent=True) or {}
    device_id = str(payload.get("device_id") or "f103").strip()
    operator_name = payload.get("operator_name")

    row = ThresholdRecord(
        device_id=device_id,
        operator_name=str(operator_name).strip() if operator_name else None,
        temp_high_c=payload.get("temp_high_c"),
        temp_recover_c=payload.get("temp_recover_c"),
        temp_repeat_ms=payload.get("temp_repeat_ms"),
        ir_repeat_ms=payload.get("ir_repeat_ms"),
        ir_rest_after_ms=payload.get("ir_rest_after_ms"),
        ir_rest_repeat_ms=payload.get("ir_rest_repeat_ms"),
        sg90_idle_deg=payload.get("sg90_idle_deg"),
        sg90_alarm_deg=payload.get("sg90_alarm_deg"),
        hcsr04_near_cm=payload.get("hcsr04_near_cm"),
        near_repeat_ms=payload.get("near_repeat_ms"),
        note=str(payload.get("note") or "").strip() or None,
    )
    db.session.add(row)
    add_log(
        "threshold_update",
        username=row.operator_name,
        device_id=device_id,
        detail=json.dumps(payload, ensure_ascii=False),
    )
    db.session.commit()
    return ok(row.to_dict(), "threshold saved", 201)


@app.get("/api/thresholds/latest")
def latest_thresholds():
    device_id = str(request.args.get("device_id") or "f103").strip()
    row = (
        ThresholdRecord.query.filter_by(device_id=device_id)
        .order_by(desc(ThresholdRecord.id))
        .first()
    )
    if not row:
        return ok(None, "no threshold record")
    return ok(row.to_dict())


@app.get("/api/thresholds/history")
def threshold_history():
    device_id = str(request.args.get("device_id") or "f103").strip()
    limit = clamp_limit(request.args.get("limit"), default=20, max_value=200)
    rows = (
        ThresholdRecord.query.filter_by(device_id=device_id)
        .order_by(desc(ThresholdRecord.id))
        .limit(limit)
        .all()
    )
    return ok([item.to_dict() for item in rows])


@app.get("/api/alerts")
def list_alerts():
    device_id = str(request.args.get("device_id") or "f103").strip()
    limit = clamp_limit(request.args.get("limit"), default=20, max_value=200)
    query = AlertRecord.query.filter_by(device_id=device_id)

    alert_type = str(request.args.get("alert_type") or "").strip()
    if alert_type:
        query = query.filter_by(alert_type=alert_type)

    status = str(request.args.get("status") or "").strip()
    if status:
        query = query.filter_by(status=status)

    start_at = parse_dt(request.args.get("start_at"))
    if start_at:
        query = query.filter(AlertRecord.triggered_at >= start_at)

    end_at = parse_dt(request.args.get("end_at"))
    if end_at:
        query = query.filter(AlertRecord.triggered_at <= end_at)

    rows = (
        query.order_by(desc(AlertRecord.triggered_at), desc(AlertRecord.id))
        .limit(limit)
        .all()
    )
    return ok([item.to_dict() for item in rows])


@app.get("/api/alerts/summary")
def alert_summary():
    device_id = str(request.args.get("device_id") or "f103").strip()
    start_at = parse_dt(request.args.get("start_at"))
    end_at = parse_dt(request.args.get("end_at"))

    query = AlertRecord.query.filter_by(device_id=device_id)
    if start_at:
        query = query.filter(AlertRecord.triggered_at >= start_at)
    if end_at:
        query = query.filter(AlertRecord.triggered_at <= end_at)

    rows = query.all()
    by_type: dict[str, int] = {}
    active_count = 0
    for row in rows:
        by_type[row.alert_type] = by_type.get(row.alert_type, 0) + 1
        if row.status == ALERT_STATUS_ACTIVE:
            active_count += 1

    return ok(
        {
            "device_id": device_id,
            "total": len(rows),
            "active": active_count,
            "resolved": len(rows) - active_count,
            "by_type": by_type,
        }
    )


@app.post("/api/logs")
def create_log():
    payload, error = required_json("action")
    if error:
        return fail(error)

    row = OperationLog(
        username=str(payload.get("username") or "").strip() or None,
        device_id=str(payload.get("device_id") or "").strip() or None,
        action=str(payload["action"]).strip(),
        detail=json.dumps(payload.get("detail"), ensure_ascii=False)
        if isinstance(payload.get("detail"), (dict, list))
        else (str(payload.get("detail")).strip() if payload.get("detail") is not None else None),
        source=str(payload.get("source") or "android").strip(),
    )
    db.session.add(row)
    db.session.commit()
    return ok(row.to_dict(), "log stored", 201)


@app.get("/api/logs")
def list_logs():
    limit = clamp_limit(request.args.get("limit"), default=50, max_value=200)
    query = OperationLog.query

    username = request.args.get("username")
    if username:
        query = query.filter_by(username=username)

    device_id = request.args.get("device_id")
    if device_id:
        query = query.filter_by(device_id=device_id)

    action = request.args.get("action")
    if action:
        query = query.filter_by(action=action)

    rows = query.order_by(desc(OperationLog.id)).limit(limit).all()
    return ok([item.to_dict() for item in rows])


def init_db() -> None:
    with app.app_context():
        db.create_all()

        admin = User.query.filter_by(username="admin").first()
        if not admin:
            admin = User(
                username="admin",
                display_name="Administrator",
                role="admin",
                password_hash=generate_password_hash("admin123"),
            )
            db.session.add(admin)
            add_log("bootstrap", username="admin", detail="default admin created", source="server")

        first_threshold = ThresholdRecord.query.first()
        if not first_threshold:
            db.session.add(
                ThresholdRecord(
                    device_id="f103",
                    operator_name="system",
                    temp_high_c=35.0,
                    temp_recover_c=33.0,
                    temp_repeat_ms=60000,
                    ir_repeat_ms=3000,
                    ir_rest_after_ms=5000,
                    ir_rest_repeat_ms=10000,
                    sg90_idle_deg=90,
                    sg90_alarm_deg=0,
                    hcsr04_near_cm=60,
                    near_repeat_ms=5000,
                    note="initial defaults",
                )
            )
            add_log(
                "bootstrap_threshold",
                username="system",
                device_id="f103",
                detail="default threshold record created",
                source="server",
            )

        db.session.commit()


def print_usage() -> None:
    print("Usage:")
    print("  python flask_server.py init-db")
    print("  python flask_server.py run")
    print("")
    print("Environment variables:")
    print("  MYSQL_HOST, MYSQL_PORT, MYSQL_USER, MYSQL_PASSWORD, MYSQL_DB")
    print("")
    print("Default admin:")
    print("  username=admin  password=admin123")


if __name__ == "__main__":
    command = sys.argv[1].strip().lower() if len(sys.argv) > 1 else "run"

    if command == "init-db":
        init_db()
        print("Database initialized.")
    elif command == "run":
        init_db()
        app.run(host="0.0.0.0", port=int(env("FLASK_PORT", "5000")), debug=True)
    else:
        print_usage()
