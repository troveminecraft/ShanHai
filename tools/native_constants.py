"""Read the same constants from source and bundled C++ headers."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]

def _constant(header, pattern):
    values = re.findall(pattern, header.read_text(encoding="utf-8"))
    if len(values) != 1:
        raise ValueError(f"Missing or ambiguous native constant in {header.name}")
    return values[0]

def kernel_version(root=ROOT):
    return _constant(root / "src/NativeRuntime.h", r'\bKernelVersion\s*\[\s*\]\s*=\s*"([^"]+)"')

def chunk_count(root=ROOT):
    return int(_constant(root / "src/WorldBounds.h", r'\bChunks\s*=\s*(\d+)\s*[,;]'))
