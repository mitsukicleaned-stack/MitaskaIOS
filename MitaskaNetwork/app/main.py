from __future__ import annotations

import base64
import hashlib
import json
import os
from datetime import datetime, timedelta, timezone
from typing import Literal

from cryptography.fernet import Fernet, InvalidToken
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat
from fastapi import Depends, FastAPI, Header, HTTPException, status
from pydantic import BaseModel, ConfigDict, Field, field_validator
from pydantic_settings import BaseSettings, SettingsConfigDict
from sqlalchemy import and_, Boolean, DateTime, Integer, String, Text, create_engine, select
from sqlalchemy.orm import DeclarativeBase, Mapped, mapped_column, sessionmaker


class Settings(BaseSettings):
    model_config = SettingsConfigDict(env_prefix="MITASKA_", env_file=".env", extra="ignore")
    database_url: str = "sqlite:///./mitaska.db"
    ingest_token: str = "CHANGE_ME"
    probe_tokens: str = "{}"
    encryption_key: str = ""
    signing_private_key: str = ""
    catalogue_max_age_seconds: int = 300
    health_max_age_seconds: int = 180
    minimum_healthy_regions: int = 2
    allowed_probe_regions: str = "eu-west,us-west,ap-southeast"
    allowed_source_ids: str = "operator-curated"
    service_version: str = "0.1.0"


settings = Settings()
engine = create_engine(
    settings.database_url,
    connect_args={"check_same_thread": False} if settings.database_url.startswith("sqlite") else {},
    pool_pre_ping=True,
)
SessionLocal = sessionmaker(bind=engine, autoflush=False, expire_on_commit=False)


class Base(DeclarativeBase):
    pass


class Candidate(Base):
    __tablename__ = "proxy_candidates"
    id: Mapped[str] = mapped_column(String(128), primary_key=True)
    kind: Mapped[str] = mapped_column(String(16), nullable=False)
    host: Mapped[str] = mapped_column(String(253), nullable=False)
    port: Mapped[int] = mapped_column(Integer, nullable=False)
    secret_encrypted: Mapped[str | None] = mapped_column(Text, nullable=True)
    username_encrypted: Mapped[str | None] = mapped_column(Text, nullable=True)
    password_encrypted: Mapped[str | None] = mapped_column(Text, nullable=True)
    source_id: Mapped[str] = mapped_column(String(128), nullable=False)
    region: Mapped[str | None] = mapped_column(String(32), nullable=True)
    active: Mapped[bool] = mapped_column(Boolean, default=True, nullable=False)
    reachable: Mapped[bool] = mapped_column(Boolean, default=False, nullable=False)
    latency_ms: Mapped[int | None] = mapped_column(Integer, nullable=True)
    checked_at: Mapped[datetime | None] = mapped_column(DateTime(timezone=True), nullable=True)
    created_at: Mapped[datetime] = mapped_column(DateTime(timezone=True), default=lambda: datetime.now(timezone.utc))



class HealthObservation(Base):
    __tablename__ = "proxy_health_observations"
    id: Mapped[str] = mapped_column(String(256), primary_key=True)
    candidate_id: Mapped[str] = mapped_column(String(128), index=True, nullable=False)
    probe_region: Mapped[str] = mapped_column(String(32), nullable=False)
    reachable: Mapped[bool] = mapped_column(Boolean, nullable=False)
    latency_ms: Mapped[int | None] = mapped_column(Integer, nullable=True)
    checked_at: Mapped[datetime] = mapped_column(DateTime(timezone=True), nullable=False)


Base.metadata.create_all(engine)


def get_fernet() -> Fernet:
    if not settings.encryption_key:
        raise RuntimeError("MITASKA_ENCRYPTION_KEY is not configured")
    try:
        return Fernet(settings.encryption_key.encode())
    except Exception as exc:
        raise RuntimeError("MITASKA_ENCRYPTION_KEY must be a valid Fernet key") from exc


def encrypt(value: str | None) -> str | None:
    return get_fernet().encrypt(value.encode()).decode() if value else None


def decrypt(value: str | None) -> str | None:
    if not value:
        return None
    try:
        return get_fernet().decrypt(value.encode()).decode()
    except InvalidToken as exc:
        raise RuntimeError("Stored proxy credential could not be decrypted") from exc


def get_signing_key() -> Ed25519PrivateKey:
    if not settings.signing_private_key:
        raise RuntimeError("MITASKA_SIGNING_PRIVATE_KEY is not configured")
    raw = base64.b64decode(settings.signing_private_key)
    return Ed25519PrivateKey.from_private_bytes(raw)


def require_ingest_token(authorization: str | None = Header(default=None)) -> None:
    expected = f"Bearer {settings.ingest_token}"
    if not settings.ingest_token or settings.ingest_token == "CHANGE_ME" or authorization != expected:
        raise HTTPException(status_code=status.HTTP_401_UNAUTHORIZED, detail="Unauthorized")

def require_probe_token(probe_region: str, authorization: str | None) -> None:
    try:
        tokens = json.loads(settings.probe_tokens)
    except json.JSONDecodeError as exc:
        raise HTTPException(503, "Probe token configuration is invalid") from exc
    expected_token = tokens.get(probe_region) if isinstance(tokens, dict) else None
    if not expected_token or authorization != f"Bearer {expected_token}":
        raise HTTPException(status_code=status.HTTP_401_UNAUTHORIZED, detail="Unauthorized")


def allowed_sources() -> set[str]:
    return {item.strip() for item in settings.allowed_source_ids.split(",") if item.strip()}

def evaluate_health_quorum(observations: list["HealthObservation"], now: datetime | None = None) -> tuple[int, int | None, datetime | None]:
    """Return fresh healthy-region count, median latency and conservative freshness timestamp."""
    now = now or datetime.now(timezone.utc)
    cutoff = now - timedelta(seconds=settings.health_max_age_seconds)
    latest_by_region = {}
    for item in observations:
        checked_at = item.checked_at
        if checked_at.tzinfo is None:
            checked_at = checked_at.replace(tzinfo=timezone.utc)
        if checked_at < cutoff or checked_at > now + timedelta(seconds=60):
            continue
        previous = latest_by_region.get(item.probe_region)
        if previous is None or checked_at > previous[0]:
            latest_by_region[item.probe_region] = (checked_at, item)
    healthy = [item for _, item in latest_by_region.values()
               if item.reachable and item.latency_ms is not None]
    latencies = sorted(item.latency_ms for item in healthy)
    median = latencies[len(latencies) // 2] if len(healthy) >= settings.minimum_healthy_regions else None
    freshness = min((checked for checked, _ in latest_by_region.values()), default=None)
    return len(healthy), median, freshness


class CandidateInput(BaseModel):
    model_config = ConfigDict(extra="forbid")
    id: str = Field(min_length=1, max_length=128)
    kind: Literal["mtproto", "socks5"]
    host: str = Field(min_length=1, max_length=253)
    port: int = Field(ge=1, le=65535)
    secret: str | None = Field(default=None, max_length=512, validate_default=True)
    username: str | None = Field(default=None, max_length=256)
    password: str | None = Field(default=None, max_length=512)
    source_id: str = Field(min_length=1, max_length=128)
    region: str | None = Field(default=None, max_length=32)

    @field_validator("host")
    @classmethod
    def validate_host(cls, value: str) -> str:
        value = value.strip().lower().rstrip(".")
        if not value or any(ch in value for ch in "/@?# ") or "://" in value:
            raise ValueError("host must be a hostname or IP address, not a URL")
        return value

    @field_validator("secret")
    @classmethod
    def require_mtproto_secret(cls, value: str | None, info):
        if info.data.get("kind") == "mtproto" and not value:
            raise ValueError("MTProto candidates require a secret")
        return value


class HealthInput(BaseModel):
    model_config = ConfigDict(extra="forbid")
    probe_region: str = Field(min_length=2, max_length=32)
    reachable: bool
    latency_ms: int | None = Field(default=None, ge=0, le=120000)
    checked_at: datetime

    @field_validator("checked_at")
    @classmethod
    def require_timezone(cls, value: datetime) -> datetime:
        if value.tzinfo is None:
            raise ValueError("checked_at must include a timezone")
        return value


class CatalogueCandidate(BaseModel):
    id: str
    kind: str
    host: str
    port: int
    secret: str | None = None
    username: str | None = None
    password: str | None = None
    source_id: str
    region: str | None = None
    latency_ms: int
    checked_at: str


app = FastAPI(title="Mitaska Global Network API", version=settings.service_version)


@app.get("/health")
def health():
    return {"status": "ok", "service": "mitaska-network", "version": settings.service_version}


@app.get("/v1/keys")
def public_keys():
    try:
        public = get_signing_key().public_key().public_bytes(Encoding.Raw, PublicFormat.Raw)
    except RuntimeError as exc:
        raise HTTPException(503, str(exc)) from exc
    return {"algorithm": "Ed25519", "key_id": hashlib.sha256(public).hexdigest()[:16],
            "public_key": base64.b64encode(public).decode()}


@app.post("/internal/v1/candidates", dependencies=[Depends(require_ingest_token)])
def ingest_candidates(items: list[CandidateInput]):
    if len(items) > 500:
        raise HTTPException(413, "Maximum 500 candidates per batch")
    accepted = 0
    rejected = 0
    with SessionLocal.begin() as db:
        for item in items:
            if item.source_id not in allowed_sources():
                rejected += 1
                continue
            row = db.get(Candidate, item.id, with_for_update=True)
            if row is None:
                row = Candidate(id=item.id, kind=item.kind, host=item.host, port=item.port,
                                source_id=item.source_id)
                db.add(row)
            else:
                # Health observations attest to a specific endpoint and credentials.
                # A reused ID must never inherit observations from another endpoint.
                existing_identity = (row.kind, row.host, row.port, decrypt(row.secret_encrypted),
                                     decrypt(row.username_encrypted), decrypt(row.password_encrypted))
                new_identity = (item.kind, item.host, item.port, item.secret or None,
                                item.username or None, item.password or None)
                if existing_identity != new_identity:
                    raise HTTPException(409, "Existing candidate ID has different connection parameters")
            row.kind, row.host, row.port = item.kind, item.host, item.port
            row.secret_encrypted = encrypt(item.secret)
            row.username_encrypted = encrypt(item.username)
            row.password_encrypted = encrypt(item.password)
            row.source_id, row.region, row.active = item.source_id, item.region, True
            # Flush so repeated IDs in the same batch see the already inserted row.
            db.flush()
            accepted += 1
    return {"accepted": accepted, "rejected_unapproved_source": rejected}


@app.get("/internal/v1/probe-queue")
def probe_queue(probe_region: str, limit: int = 50,
                authorization: str | None = Header(default=None)):
    require_probe_token(probe_region, authorization)
    allowed_regions = {item.strip() for item in settings.allowed_probe_regions.split(",") if item.strip()}
    if probe_region not in allowed_regions:
        raise HTTPException(403, "Probe region is not approved")
    if not 1 <= limit <= 100:
        raise HTTPException(422, "limit must be between 1 and 100")
    cutoff = datetime.now(timezone.utc) - timedelta(seconds=settings.health_max_age_seconds)
    with SessionLocal() as db:
        rows = db.scalars(select(Candidate).outerjoin(HealthObservation, and_(
            HealthObservation.candidate_id == Candidate.id,
            HealthObservation.probe_region == probe_region,
        )).where(
            Candidate.active.is_(True),
            Candidate.source_id.in_(allowed_sources()),
            (HealthObservation.checked_at.is_(None)) | (HealthObservation.checked_at < cutoff),
        ).order_by(HealthObservation.checked_at.asc().nullsfirst(), Candidate.id).limit(limit)).all()
        candidates = [{
            "id": row.id, "kind": row.kind, "host": row.host, "port": row.port,
            "secret": decrypt(row.secret_encrypted),
            "username": decrypt(row.username_encrypted),
            "password": decrypt(row.password_encrypted),
            "source_id": row.source_id,
        } for row in rows]
    return {"probe_region": probe_region, "candidates": candidates}


@app.post("/internal/v1/candidates/{candidate_id}/health")
def update_health(candidate_id: str, health: HealthInput,
                  authorization: str | None = Header(default=None)):
    require_probe_token(health.probe_region, authorization)
    allowed_regions = {item.strip() for item in settings.allowed_probe_regions.split(",") if item.strip()}
    if health.probe_region not in allowed_regions:
        raise HTTPException(403, "Probe region is not approved")
    checked_at = health.checked_at.astimezone(timezone.utc)
    if checked_at > datetime.now(timezone.utc) + timedelta(seconds=60):
        raise HTTPException(422, "checked_at is too far in the future")
    observation_id = f"{candidate_id}:{health.probe_region}"
    with SessionLocal.begin() as db:
        row = db.get(Candidate, candidate_id, with_for_update=True)
        if row is None:
            raise HTTPException(404, "Candidate not found")
        observation = db.get(HealthObservation, observation_id)
        if observation is None:
            observation = HealthObservation(id=observation_id, candidate_id=candidate_id,
                                             probe_region=health.probe_region,
                                             reachable=health.reachable,
                                             latency_ms=health.latency_ms if health.reachable else None,
                                             checked_at=checked_at)
            db.add(observation)
        else:
            previous_time = observation.checked_at
            if previous_time.tzinfo is None:
                previous_time = previous_time.replace(tzinfo=timezone.utc)
            if previous_time > checked_at:
                raise HTTPException(409, "Out-of-order health result")
            observation.reachable = health.reachable
            observation.latency_ms = health.latency_ms if health.reachable else None
            observation.checked_at = checked_at

        db.flush()
        observations = db.scalars(select(HealthObservation).where(
            HealthObservation.candidate_id == candidate_id,
        )).all()
        healthy_count, median_latency, freshness = evaluate_health_quorum(observations)
        row.reachable = median_latency is not None
        row.latency_ms = median_latency
        row.checked_at = freshness
    return {"updated": True, "healthy_regions": healthy_count,
            "required_healthy_regions": settings.minimum_healthy_regions,
            "catalogue_eligible": row.reachable}


@app.get("/v1/catalogue")
def catalogue(region: str | None = None):
    cutoff = datetime.now(timezone.utc) - timedelta(seconds=min(settings.catalogue_max_age_seconds, settings.health_max_age_seconds))
    with SessionLocal() as db:
        query = select(Candidate).where(
            Candidate.active.is_(True),
            Candidate.source_id.in_(allowed_sources()),
            Candidate.reachable.is_(True),
            Candidate.checked_at.is_not(None),
            Candidate.checked_at >= cutoff,
            Candidate.latency_ms.is_not(None),
        )
        if region:
            query = query.where((Candidate.region == region) | (Candidate.region.is_(None)))
        rows = db.scalars(query.order_by(Candidate.latency_ms.asc()).limit(100)).all()
        entries = []
        for row in rows:
            entries.append(CatalogueCandidate(
                id=row.id, kind=row.kind, host=row.host, port=row.port,
                secret=decrypt(row.secret_encrypted),
                username=decrypt(row.username_encrypted),
                password=decrypt(row.password_encrypted),
                source_id=row.source_id, region=row.region,
                latency_ms=row.latency_ms,
                checked_at=row.checked_at.isoformat(),
            ).model_dump(exclude_none=True))
    payload = {"schema": 1, "generated_at": datetime.now(timezone.utc).replace(microsecond=0).isoformat().replace("+00:00", "Z"),
               "max_age_seconds": settings.catalogue_max_age_seconds, "candidates": entries}
    canonical = json.dumps(payload, sort_keys=True, separators=(",", ":"), ensure_ascii=False).encode()
    try:
        signature = get_signing_key().sign(canonical)
        public = get_signing_key().public_key().public_bytes(Encoding.Raw, PublicFormat.Raw)
    except RuntimeError as exc:
        raise HTTPException(503, str(exc)) from exc
    return {"payload": payload,
            "signature": base64.b64encode(signature).decode(),
            "key_id": hashlib.sha256(public).hexdigest()[:16],
            "algorithm": "Ed25519"}


@app.get("/")
def root():
    return {"service": "Mitaska Global Network API", "docs": "/docs", "health": "/health"}
