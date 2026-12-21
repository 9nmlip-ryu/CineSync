"""Measure verified loopback transfers with two local workers, no DHT or trackers."""
import argparse
from contextlib import contextmanager
from hashlib import sha1, sha256
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from urllib.parse import quote
from pathlib import Path
from queue import Queue
import statistics
import subprocess
import tempfile
from threading import Thread
import time


def require(condition, message):
    if not condition:
        raise RuntimeError(str(message))


def send(worker, **fields):
    worker.stdin.write(json.dumps(fields).encode("ascii") + b"\n")
    worker.stdin.flush()


@contextmanager
def start(exe, root, **options):
    worker = subprocess.Popen([exe], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              cwd=root, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    replies = Queue()

    def collect():
        for line in worker.stdout:
            replies.put(json.loads(line))
        replies.put({"error": "worker exited with code %08x" % (worker.wait() & 0xffffffff)})

    thread = Thread(target=collect, daemon=True)
    thread.start()
    try:
        send(worker, offline=True, path=str(root), config=str(root / "cfg"),
             selected=[0], **options)
        yield worker, replies
    finally:
        if worker.poll() is None:
            try:
                send(worker, stop=True)
                worker.wait(timeout=6)
            except (OSError, subprocess.TimeoutExpired):
                worker.kill()
                worker.wait()
        thread.join(timeout=2)
        worker.stdout.close()
        try:
            worker.stdin.close()
        except OSError:
            pass


def prepare(folder, meta):
    (folder / "cfg").mkdir(parents=True)
    (folder / "cfg/meta.torrent").write_bytes(meta)
    (folder / ".cinesync-incomplete").touch()


def receive(queue, key, seconds=180):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        msg = queue.get(timeout=6)
        require(msg is not None and "error" not in msg, msg)
        if key in msg:
            return msg
    raise TimeoutError((key, msg))


def verify_policy(exe):
    def inspect(**opts):
        r = subprocess.run([exe, "--inspect-settings"], input=json.dumps(opts),
                           capture_output=True, text=True, timeout=8, check=True)
        return json.loads(r.stdout)
    require(inspect() == dict(policy=True, connections=64, diskThreads=2, cacheMiB=32, upnp=False,
                              natpmp=False, down=0, up=0), "default policy")
    for name in ("upnp", "natpmp"):
        setting = inspect(**{name: True})
        require(setting[name] and setting["natpmp" if name == "upnp" else "upnp"] is False, name)
    require(inspect(connections=10000)["connections"] == 512, "upper bound")
    require(inspect(connections=-1)["connections"] == 8, "lower bound")
    require(inspect(diskThreads=99)["diskThreads"] == 1, "disk fallback")
    require(inspect(cacheMiB=1)["cacheMiB"] == 8 and inspect(cacheMiB=512)["cacheMiB"] == 128, "cache bounds")


def checkpoints(candidate, cycles):
    # Alternate I/O backends on the same incomplete magnet. Exiting with no
    # reply, crashing after writing a file, and writing a truncated file all fail.
    with tempfile.TemporaryDirectory(prefix="bt-cycles-") as tmp:
        root = Path(tmp)
        cfg = root / "cfg"
        cfg.mkdir()
        (root / ".cinesync-incomplete").touch()
        (cfg / "magnet.txt").write_text("magnet:?xt=urn:btih:" + "46".zfill(40), encoding="ascii")
        for i in range(cycles):
            with start(candidate, root, diskThreads=2 if i % 2 == 0 else 4) as (proc, q):
                receive(q, "state")
                send(proc, stop=True)
                require(receive(q, "stopped")["complete"] is False, "unexpected completion")
                require(proc.wait(timeout=6) == 0, "unclean exit")
            require((cfg / "resume.bin").stat().st_size > 100, "empty checkpoint")
        # Block the staging path only in this fixture. Failure must leave the
        # previous checkpoint intact and must not acknowledge the stop.
        saved = (cfg / "resume.bin").read_bytes()
        (cfg / "resume.bin.tmp").mkdir()
        with start(candidate, root) as (proc, q):
            receive(q, "state")
            send(proc, stop=True)
            require(proc.wait(timeout=6) == 1, "failed save acknowledged")
            result = q.get(timeout=3)
            require("error" in result and "stopped" not in result, result)
        require((cfg / "resume.bin").read_bytes() == saved, "damaged previous checkpoint")
        print(cycles, "restart cycles and failed-write recovery OK", flush=True)


def recovery(candidate):
    with tempfile.TemporaryDirectory(prefix="bt-resume-") as tmp:
        root = Path(tmp)
        cfg = root / "cfg"
        cfg.mkdir()
        (root / ".cinesync-incomplete").touch()
        (cfg / "magnet.txt").write_text("magnet:?xt=urn:btih:" + "42".zfill(40), encoding="ascii")
        resume = cfg / "resume.bin"
        resume.write_bytes(b"damaged")
        block = cfg / "resume.bin.tmp"
        block.mkdir()
        with start(candidate, root) as (proc, q):
            first = receive(q, "windowDown", 17)
            require(first["idleSeconds"] >= 11 and first["windowDown"] == first["windowUp"] == 0, first)
            while receive(q, "idleSeconds")["idleSeconds"] < 32:
                pass
            require(resume.read_bytes() == b"damaged", "non-atomic overwrite")
            block.rmdir()
            for _ in range(15):
                receive(q, "state")
                if resume.stat().st_size > 100:
                    break
            require(resume.stat().st_size > 100, "periodic save did not recover")
            proc.kill()
            proc.wait(timeout=5)
        with start(candidate, root) as (proc, q):
            receive(q, "state")
            send(proc, stop=True)
            require(receive(q, "stopped")["complete"] is False, "restarted partial considered complete")
        print("Metadata idle window, blocked staging, periodic retry and abrupt restart OK", flush=True)
        saved = resume.read_bytes()
        block.mkdir()
        begin = time.monotonic()
        with start(candidate, root) as (proc, q):
            receive(q, "state")
            while True:
                msg = q.get(timeout=5)
                if "error" in msg:
                    break
        elapsed = time.monotonic() - begin
        require(45 <= elapsed < 64 and resume.read_bytes() == saved, "failed checkpoint deadline")
        print(f"Blocked save stopped safely after {elapsed:.2f}s, previous checkpoint intact", flush=True)


def tracker_sources(candidate):
    # No public hostnames or ports. A known same-hash resume must not restore
    # non-public URLs after the source is replaced by a verified attachment.
    with tempfile.TemporaryDirectory(prefix="bt-sources-") as tmp:
        root = Path(tmp)
        cfg = root / "cfg"
        cfg.mkdir()
        (root / ".cinesync-incomplete").touch()
        info = b"d6:lengthi8e4:name8:test.mkv12:piece lengthi16384e6:pieces20:" + sha1(b"CineSync").digest() + b"e"
        magnet = "magnet:?xt=urn:btih:" + sha1(info).hexdigest()
        public = "http://127.0.0.1:1/announce"
        unshared = "http://127.0.0.1:1/private-copy/announce"
        src = cfg / "magnet.txt"
        src.write_text(magnet + "&tr=" + quote(unshared, safe="") + "&tr=" + quote(public, safe=""), encoding="ascii")
        with start(candidate, root) as (proc, q):
            receive(q, "state")
            send(proc, stop=True)
            receive(q, "stopped")
        (cfg / "meta.torrent").write_bytes(b"d4:info" + info + b"e")
        src.write_text(magnet + "&tr=" + quote(public, safe="") + "&tr=" + quote(unshared, safe=""), encoding="ascii")
        with start(candidate, root) as (proc, q):
            require(receive(q, "trackers")["trackers"] == 1, "unexpected source list")
            send(proc, stop=True)
            receive(q, "stopped")
        resumed = (cfg / "resume.bin").read_bytes()
        require(unshared.encode() not in resumed and public.encode() in resumed, "tracker isolation")
        src.write_text(magnet.replace(sha1(info).hexdigest(), "23".zfill(40)) + "&tr=" + quote(public, safe=""))
        with start(candidate, root, verify=True) as (proc, q):
            require(receive(q, "trackers")["trackers"] == 0, "merged an unrelated torrent")
        info = info[:-1] + b"7:privatei1ee"
        (cfg / "meta.torrent").write_bytes(b"d4:info" + info + b"e")
        src.write_text("magnet:?xt=urn:btih:" + sha1(info).hexdigest() + "&tr=" + quote(public, safe=""))
        with start(candidate, root, verify=True) as (proc, q):
            require(receive(q, "trackers")["trackers"] == 0, "merged a private torrent")
        print("Public, duplicate, unshared, unrelated and private tracker sources OK", flush=True)

    paths = set()

    class Tracker(BaseHTTPRequestHandler):
        def do_GET(self):
            paths.add(self.path.split("?")[0])
            payload = b"d8:intervali120e5:peers0:e"
            self.send_response(200)
            self.send_header("Content-Length", str(len(payload)))
            self.end_headers()
            self.wfile.write(payload)

        def log_message(self, *args):
            pass

    with HTTPServer(("127.0.0.1", 0), Tracker) as server, tempfile.TemporaryDirectory(prefix="bt-tracker-") as tmp:
        thread = Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            root = Path(tmp)
            info = b"d6:lengthi8e4:name8:test.mkv12:piece lengthi16384e6:pieces20:" + sha1(b"CineSync").digest() + b"e"
            prepare(root, b"d4:info" + info + b"e")
            magnet = "magnet:?xt=urn:btih:" + sha1(info).hexdigest()
            endpoint = "http://127.0.0.1:" + str(server.server_port)
            for path in ["/mock/announce", "/announce", "/announce", "/other"]:
                magnet += "&tr=" + quote(endpoint + path, safe="")
            (root / "cfg/magnet.txt").write_text(magnet)
            with start(candidate, root) as (proc, q):
                for _ in range(8):
                    msg = receive(q, "state")
                    require(msg["trackers"] == 1, "not deduplicated")
                    if msg["trackerReplies"]:
                        break
        finally:
            server.shutdown()
            thread.join(timeout=2)
        require(paths == {"/announce"} and msg["trackerReplies"], "unexpected tracker requests")
        print("Local tracker received only /announce", flush=True)


def benchmark(baseline, candidate, mib, rounds, parallel_only):
    verify_policy(candidate)
    # Unique synthetic chunks, identical in all runs, no network addresses in the torrent.
    with tempfile.TemporaryDirectory(prefix="bt-verify-") as tmp:
        root = Path(tmp)
        src = root / "seed"
        src.mkdir()
        target = "clip.bin"
        hashes = bytearray()
        full = sha256()
        with (src / target).open("wb") as out:
            for i in range(mib * 4):
                piece = sha256(i.to_bytes(4, "little")).digest() * 8192
                hashes.extend(sha1(piece).digest())
                full.update(piece)
                out.write(piece)
        meta = (f"d4:infod6:lengthi{mib * 1048576}e4:name8:clip.bin12:piece lengthi262144e"
                f"6:pieces{len(hashes)}:").encode() + hashes + b"ee"
        prepare(src, meta)
        probe = root / "policy"
        prepare(probe, meta)
        with start(candidate, probe, report_policy=True, connections=42,
                   upnp=True, natpmp=True) as (proc, replies):
            state = receive(replies, "policy")
            require(state["connections"] == 42 and not state["upnp"] and not state["natpmp"], state)
            send(proc, down=65536, up=16384, connections=96, diskThreads=4, cacheMiB=48, hold=True,
                 natpmp=True, upnp=True, offline=False)
            state = receive(replies, "policy")
            require(state == dict(policy=True, connections=96, diskThreads=2, cacheMiB=48, upnp=False,
                                  natpmp=False, down=65536, up=16384), state)
            send(proc, stop=True)
            require(receive(replies, "stopped")["complete"] is False, "checkpoint")
            require(proc.wait(timeout=6) == 0, "probe exit")
        print("Configuration, hot limits and offline isolation OK", flush=True)
        options = [("baseline", baseline, 1), ("compat", candidate, 1),
                   ("parallel2", candidate, 2), ("parallel4", candidate, 4)]
        if parallel_only:
            options = options[2:]
        times = {k: [] for k, _, _ in options}
        with start(baseline, src, seed=True, report_port=True) as (seed, q):
            port = receive(q, "port")["port"]
            require(receive(q, "verified")["verified"], "source verification")
            for i in range(rounds):
                for name, exe, threads in options:
                    folder = root / f"{i}-{name}"
                    prepare(folder, meta)
                    begin = time.perf_counter()
                    with start(exe, folder, loopback_port=port, diskThreads=threads,
                               report_policy=True) as (proc, responses):
                        if name != "baseline":
                            state = receive(responses, "policy")
                            require(state["diskThreads"] == threads and state["connections"] == 64, state)
                        require(receive(responses, "stopped")["complete"], "incomplete")
                        require(proc.wait(timeout=6) == 0, "unclean exit")
                    seconds = time.perf_counter() - begin
                    with (folder / target).open("rb") as received:
                        digest = sha256()
                        for block in iter(lambda: received.read(1024 * 1024), b""):
                            digest.update(block)
                    require(digest.digest() == full.digest(), "wrong payload")
                    require((folder / "cfg/resume.bin").stat().st_size > 100, "missing checkpoint")
                    times[name].append(round(seconds, 4))
                    print(name, i + 1, round(seconds, 4), "s", flush=True)
                    (folder / target).unlink()
                options = options[1:] + options[:1]
            send(seed, stop=True)
            require(seed.wait(timeout=6) == 0, "seed exit")
        require(not list(root.rglob("dht-nodes-v1.json")), "unexpected DHT activity")
        checks = {k: {"seconds": v, "median_MiB_s": round(mib / statistics.median(v), 2)}
                  for k, v in times.items()}
        print(json.dumps(dict(MiB=mib, sha256=full.hexdigest(), results=checks)))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--mib", type=int, default=96)
    parser.add_argument("--rounds", type=int, default=4)
    parser.add_argument("--parallel-only", action="store_true")
    parser.add_argument("--cycles", type=int, default=0, help="test checkpoint restarts only")
    parser.add_argument("--recovery", action="store_true")
    parser.add_argument("--sources", action="store_true")
    args = parser.parse_args()
    require(1 <= args.mib <= 512 and 1 <= args.rounds <= 30, "benchmark size")
    if args.recovery:
        recovery(args.candidate.resolve(strict=True))
    elif args.sources:
        tracker_sources(args.candidate.resolve(strict=True))
    elif args.cycles:
        require(1 <= args.cycles <= 1000, "cycle count")
        checkpoints(args.candidate.resolve(strict=True), args.cycles)
    else:
        benchmark(args.baseline.resolve(strict=True), args.candidate.resolve(strict=True),
                  args.mib, args.rounds, args.parallel_only)
