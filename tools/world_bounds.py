"""Offline generation extent shares the native build boundary."""
from native_constants import chunk_count
CHUNKS=chunk_count()
HALF=CHUNKS*8
SIDE=HALF*2
MIN=-HALF
MAX=HALF-1
