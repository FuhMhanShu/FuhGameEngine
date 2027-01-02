"""Read-only, same-repository preview of genuine successful CI screenshots.

The ZIP and source image remain unchanged. JPEG is a transport view at the
original dimensions. This helper never decides whether a visual review passes.
"""
import base64
import hashlib
import io
import json
import os
import re
import subprocess
import sys
import zipfile

from PIL import Image

MAX_ZIP = 100 * 1024 * 1024
MAX_IMAGE = 12 * 1024 * 1024
MAX_PIXELS = 4096 * 4096
MAX_PREVIEW = 2 * 1024 * 1024
CHUNK = 3072
Image.MAX_IMAGE_PIXELS = MAX_PIXELS


def parse_requests(value):
    """Validate all inputs before any API request; no arbitrary URLs or paths."""
    requests = json.loads(value)
    if not isinstance(requests, list) or not 1 <= len(requests) <= 3:
        raise ValueError("expected one to three review requests")
    total = 0
    for request in requests:
        if not isinstance(request, dict) or set(request) != {"artifact", "run", "head", "images"}:
            raise ValueError("expected artifact, run, head and images")
        for key in ("artifact", "run"):
            if type(request[key]) is not int or request[key] <= 0:
                raise ValueError(f"{key} must be a positive numeric ID")
        if not isinstance(request["head"], str) or not re.fullmatch(r"[a-f0-9]{40}", request["head"]):
            raise ValueError("expected an exact lowercase head SHA")
        images = request["images"]
        if not isinstance(images, list) or not 1 <= len(images) <= 6:
            raise ValueError("expected one to six screenshot names")
        for name in images:
            if not isinstance(name, str) or not re.fullmatch(
                r"[A-Za-z0-9][A-Za-z0-9_.-]{0,80}\.(png|ppm|jpe?g)", name
            ):
                raise ValueError("screenshot name must be a simple image basename")
        if len(set(images)) != len(images):
            raise ValueError("duplicate screenshot name")
        total += len(images)
    if total > 8:
        raise ValueError("at most eight screenshots per review")
    return requests


def validate_metadata(request, artifact, run):
    """Only unexpired artifacts from a successful run of the exact head."""
    if artifact.get("id") != request["artifact"] or artifact.get("expired") is not False:
        raise ValueError("artifact missing or expired")
    source = artifact.get("workflow_run") or {}
    if source.get("id") != request["run"] or source.get("head_sha") != request["head"]:
        raise ValueError("artifact run or head mismatch")
    if run.get("id") != request["run"] or run.get("head_sha") != request["head"]:
        raise ValueError("workflow run or head mismatch")
    if run.get("status") != "completed" or run.get("conclusion") != "success":
        raise ValueError("source workflow must have completed successfully")
    size = artifact.get("size_in_bytes")
    if type(size) is not int or not 0 < size <= MAX_ZIP:
        raise ValueError("artifact exceeds review size limit")


def api(repository, endpoint):
    # gh uses the job's read-only GH_TOKEN and handles GitHub artifact redirects.
    # No shell interpolation, external upload, or cross-repository lookup.
    return subprocess.run(
        ["gh", "api", "--method", "GET", f"repos/{repository}/actions/{endpoint}"],
        check=True, stdout=subprocess.PIPE,
    ).stdout


def to_preview(source_bytes):
    """Decode a valid image, preserve dimensions, return JPEG and source hash."""
    if not 0 < len(source_bytes) <= MAX_IMAGE:
        raise ValueError("source screenshot exceeds review size limit")
    with Image.open(io.BytesIO(source_bytes)) as source:
        if source.format not in {"PNG", "PPM", "JPEG"}:
            raise ValueError("not a supported screenshot image")
        width, height = source.size
        if not 0 < width <= 4096 or not 0 < height <= 4096:
            raise ValueError("source screenshot dimensions exceed limit")
        if width * height > MAX_PIXELS:
            raise ValueError("source screenshot pixel count exceeds limit")
        output = io.BytesIO()
        source.convert("RGB").save(output, "JPEG", quality=92, optimize=True)
    data = output.getvalue()
    if not 0 < len(data) <= MAX_PREVIEW:
        raise ValueError("JPEG preview exceeds review size limit")
    return width, height, hashlib.sha256(source_bytes).hexdigest(), data


def review(repository, request):
    artifact_id, run_id = request["artifact"], request["run"]
    metadata = json.loads(api(repository, f"artifacts/{artifact_id}"))
    run = json.loads(api(repository, f"runs/{run_id}"))
    validate_metadata(request, metadata, run)
    archive_bytes = api(repository, f"artifacts/{artifact_id}/zip")
    if not 0 < len(archive_bytes) <= MAX_ZIP:
        raise ValueError("downloaded archive exceeds review size limit")
    with zipfile.ZipFile(io.BytesIO(archive_bytes)) as archive:
        for name in request["images"]:
            # Exact archive member only; never extract arbitrary archive paths.
            infos = [entry for entry in archive.infolist() if entry.filename == name]
            if len(infos) != 1 or infos[0].is_dir() or not 0 < infos[0].file_size <= MAX_IMAGE:
                raise ValueError(f"missing, ambiguous or oversized screenshot: {name}")
            width, height, digest, preview = to_preview(archive.read(infos[0]))
            encoded = base64.b64encode(preview).decode("ascii")
            chunks = [encoded[i:i+CHUNK] for i in range(0, len(encoded), CHUNK)]
            print("FPS_REVIEW_BEGIN " + json.dumps({
                "artifact": artifact_id, "run": run_id, "head": request["head"],
                "name": name, "width": width, "height": height,
                "source_sha256": digest, "preview_sha256": hashlib.sha256(preview).hexdigest(),
                "chunks": len(chunks), "mime": "image/jpeg",
            }, separators=(",", ":")))
            for index, chunk in enumerate(chunks):
                print(f"FPS_REVIEW_DATA {artifact_id} {name} {index} {chunk}")
            print(f"FPS_REVIEW_END {artifact_id} {name}")


def main():
    repository = os.environ["GITHUB_REPOSITORY"]
    if not re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repository):
        raise ValueError("invalid repository")
    for request in parse_requests(os.environ["REVIEW_REQUESTS"]):
        review(repository, request)
    return 0


if __name__ == "__main__":
    sys.exit(main())
