from __future__ import annotations

import hashlib
from pathlib import Path
from typing import Optional

try:
    import truststore

    truststore.inject_into_ssl()
except ImportError:
    pass

import requests

PROJECT_ROOT = Path(__file__).resolve().parent.parent
CACHE_DIR = PROJECT_ROOT / "data" / "udpipe_cache"
LOCAL_MODEL_PATH = PROJECT_ROOT / "models" / "ukrainian-iu-ud-2.5-191206.udpipe"
LINDAT_URL = "https://lindat.mff.cuni.cz/services/udpipe/api/process"
UDPIPE_MODEL = "ukrainian-iu-ud-2.12-230717"

_local_model: Optional[object] = None


def _parse_with_lindat(text: str) -> Optional[str]:
    try:
        response = requests.post(
            LINDAT_URL,
            data={
                "model": UDPIPE_MODEL,
                "tokenizer": "",
                "tagger": "",
                "parser": "",
                "data": text,
            },
            timeout=12,
        )
        if response.status_code != 200:
            return None
        payload = response.json()
        result = payload.get("result")
        if isinstance(result, str) and result.strip():
            return result
    except Exception:
        return None
    return None


def _parse_with_local_model(text: str) -> str:
    global _local_model
    if not LOCAL_MODEL_PATH.is_file():
        raise RuntimeError(
            f"UDPipe 2.12 LINDAT API unreachable and local model not found at {LOCAL_MODEL_PATH}"
        )

    try:
        from ufal.udpipe import Model, Pipeline
    except ImportError as exc:
        raise RuntimeError(f"Failed to import ufal.udpipe fallback: {exc}") from exc

    if _local_model is None:
        loaded = Model.load(str(LOCAL_MODEL_PATH))
        if loaded is None:
            raise RuntimeError(f"Failed to load local UDPipe model from {LOCAL_MODEL_PATH}")
        _local_model = loaded

    pipeline = Pipeline(_local_model, "tokenize", Pipeline.DEFAULT, Pipeline.DEFAULT, "conllu")
    conllu = pipeline.process(text)
    if not conllu or not conllu.strip():
        raise RuntimeError("Local UDPipe pipeline returned empty CoNLL-U output")
    return conllu


def parse(text: str) -> str:
    cleaned = text.strip()
    if not cleaned:
        return ""

    digest = hashlib.sha256(cleaned.encode("utf-8")).hexdigest()
    cache_file = CACHE_DIR / f"{digest}.conllu"
    if cache_file.is_file():
        return cache_file.read_text(encoding="utf-8")

    conllu = _parse_with_lindat(cleaned)
    if conllu is not None:
        CACHE_DIR.mkdir(parents=True, exist_ok=True)
        cache_file.write_text(conllu, encoding="utf-8")
        return conllu

    return _parse_with_local_model(cleaned)
