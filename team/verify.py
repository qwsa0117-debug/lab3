from pathlib import Path
import base64
import os
import socket
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
TEAM = ROOT / "team"
PORT = 5003

def wait_for(predicate, seconds=12):
    until = time.monotonic() + seconds
    while time.monotonic() < until:
        if predicate():
            return
        time.sleep(0.05)
    raise TimeoutError("Timed out waiting for the messenger result")

def connect():
    peer = socket.create_connection(("127.0.0.1", PORT), timeout=3)
    peer.settimeout(3)
    return peer

def stop(process):
    if process.poll() is None:
        process.terminate()
    try:
        process.wait(timeout=4)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait(timeout=4)

def check_protocol():
    with connect() as alice, connect() as bob, connect() as other:
        channels = [p.makefile("rb") for p in (alice, bob, other)]
        try:
            for ch in channels:
                assert ch.readline() == b"READY\n"
            alice.sendall(b"JOIN lab3 al")
            alice.sendall(b"ice\n")
            assert channels[0].readline() == b"OK Joined room\n"
            bob.sendall(b"JOIN lab3 alice\n")
            other.sendall(b"JOIN other carol\n")
            assert channels[1].readline() == b"ERR Name already used in this room\n"
            assert channels[2].readline() == b"OK Joined room\n"
            bob.sendall(b"JOIN lab3 bob\n")
            assert channels[1].readline() == b"OK Joined room\n"
            original = bytes(range(256))
            payload = base64.b64encode(original)
            alice.sendall(b"MSG hello lab3\nFILE sample.bin "+payload+b"\n")
            assert channels[1].readline() == b"MSG alice hello lab3\n"
            row = channels[1].readline()
            assert row.startswith(b"FILE alice sample.bin ")
            assert base64.b64decode(row.split(b" ")[3].strip()) == original
            other.settimeout(0.4)
            try:
                assert not other.recv(1), "Message crossed room boundary"
            except socket.timeout:
                pass
            bob.sendall(b"MSG message from bob\n")
            assert channels[0].readline() == b"MSG bob message from bob\n"
            print("Registration, duplicate name, room isolation, chat and file equality: PASS")
        finally:
            for c in channels:
                c.close()

def check_gui():
    logs = ROOT / "logs"
    logs.mkdir(exist_ok=True)
    shot = logs / "10_messenger.png"
    with tempfile.TemporaryDirectory() as temporary:
        data = Path(temporary)
        dest = data / "received"
        bob_log = logs / "10_messenger_bob.txt"
        with bob_log.open("w") as stream:
            bob = subprocess.Popen([TEAM/"messenger_client","Bob","lab3","--receive-dir",dest],
                cwd=ROOT, stdout=stream, stderr=subprocess.STDOUT,
                env={**os.environ,"LAB3_CAPTURE":str(shot)})
            try:
                wait_for(lambda: "OK Joined room" in bob_log.read_text())
                with (logs/"10_messenger_alice.txt").open("w") as alice_log:
                    alice = subprocess.Popen([TEAM/"messenger_client","Alice","lab3","--send-demo",ROOT/"sample.txt"],
                        cwd=ROOT,stdout=alice_log,stderr=subprocess.STDOUT)
                    try:
                        wait_for(lambda: (dest/"sample.txt").is_file() and shot.is_file()
                                 and shot.stat().st_size > 0)
                        assert (dest/"sample.txt").read_bytes() == (ROOT/"sample.txt").read_bytes()
                        result = bob_log.read_text()
                        assert "Alice: Hello Bob, here is the Lab3 file." in result
                        assert "Received sample.txt from Alice" in result
                    finally:
                        stop(alice)
            finally:
                stop(bob)
    print("GTK messenger window, message, file transfer and screenshot: PASS")

if __name__ == "__main__":
    import sys
    logs = ROOT/"logs"
    logs.mkdir(exist_ok=True)
    with (logs/"10_messenger_server.txt").open("w") as f:
        process = subprocess.Popen([TEAM/"messenger_server"], cwd=ROOT,
                                   stdout=f,stderr=subprocess.STDOUT)
        try:
            wait_for(lambda: "messenger ready" in (logs/"10_messenger_server.txt").read_text())
            check_protocol()
            if "--gui" in sys.argv:
                check_gui()
        finally:
            stop(process)
