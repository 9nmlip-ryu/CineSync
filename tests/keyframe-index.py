"""Optional offline cross-check against libavformat. Requires PyAV and NumPy."""
from fractions import Fraction
from pathlib import Path
import subprocess
import sys
import tempfile

import av
import numpy as np


def verify(exe, path, codec, variable):
    with av.open(str(path), "w") as output:
        stream = output.add_stream(codec, rate=25)
        stream.width, stream.height = 160, 96
        stream.pix_fmt = "yuv420p"
        stream.codec_context.time_base = Fraction(1, 1000)
        stream.options = {"g": "25", "bf": "3", "threads": "1"}
        if codec == "libx265":
            stream.options["x265-params"] = "pools=none:frame-threads=1:log-level=error:keyint=25:scenecut=0"
        tick = 0
        for i in range(152):
            data = np.full((96, 160, 3), 55, dtype=np.uint8)
            data[:, i % 125:i % 125 + 24] = 223
            frame = av.VideoFrame.from_ndarray(data, format="rgb24")
            frame.time_base = Fraction(1, 1000)
            frame.pts = tick
            tick += (30 if i % 3 else 60) if variable else 40
            output.mux(stream.encode(frame))
        output.mux(stream.encode())
    with av.open(str(path)) as source:
        expected = sorted(float(p.pts * p.time_base) for p in source.demux(video=0)
                          if p.is_keyframe and p.pts is not None)
    actual = list(map(float, subprocess.check_output([exe, "--index", str(path.resolve())]).split()))
    if len(expected) < 4 or len(actual) != len(expected) or max(abs(a - b) for a, b in zip(actual, expected)) > .001:
        raise AssertionError((path.name, expected, actual))
    print("PASS", path.name, len(actual), "keyframes")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        for fmt in ("mp4", "mkv"):
            for codec in ("libx264", "libx265"):
                for vfr in (False, True):
                    verify(sys.argv[1], Path(temp) / f"{codec}-{int(vfr)}.{fmt}", codec, vfr)
