from pathlib import Path
import re, select, shlex, subprocess

logs = Path("logs")
logs.mkdir(exist_ok=True)

def journal(name, *parts):
    text = "\n".join(parts) + "\n"
    (logs / f"{name}.txt").write_text(text)
    print(text, end="")

def run(*args):
    return subprocess.run(args, text=True, stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT, timeout=45, check=True).stdout.rstrip()

def start(*args):
    return subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, bufsize=1)

def line(p):
    if not select.select([p.stdout], [], [], 18)[0]:
        raise RuntimeError(f"{p.args}: timed out")
    return p.stdout.readline().rstrip()

def stop(p):
    if p.poll() is None:
        p.terminate()
    p.communicate(timeout=10)

journal("00_env", "$ cat /etc/alpine-release", run("cat", "/etc/alpine-release"),
        "$ gcc --version | head -1", run("gcc","--version").splitlines()[0],
        "$ make core", run("make","core"))
for name, exe in [("02_thread","thread_demo"),("03_buffer","bounded_buffer"),
                  ("04_alternate","alternate")]:
    result = run(f"./{exe}")
    if exe == "thread_demo":
        assert result.endswith("result=49")
    elif exe == "bounded_buffer":
        put = re.findall(r"put (\d+)",result)
        got = re.findall(r"got (\d+)",result)
        assert put == got and sorted(put) == list(map(str,[101,102,103,104,201,202,203,204]))
        assert all(0 <= int(x) <= 3 for x in re.findall(r"count=(\d+)/3",result))
        assert result.endswith("produced=8 consumed=8 remaining=0")
    else:
        turns = re.findall(r"\[\s*([\d.]+)s\] hello (child|parent)",result)
        assert [role for _, role in turns] == ["child","parent"] * 3
        assert all(0.95 <= float(b[0]) - float(a[0]) <= 2.5 for a,b in zip(turns,turns[1:]))
    journal(name, f"$ ./{exe}", result)

echo = start("./tcp_echo","server")
try:
    first = line(echo)
    client = run("./tcp_echo","client","hello socket")
    rest, _ = echo.communicate(timeout=10)
    assert echo.returncode == 0 and client == "client received: hello socket"
    assert "server received: hello socket" in rest
    journal("05_socket", "[Server] $ ./tcp_echo server",first,rest.rstrip(),
            '[Client] $ ./tcp_echo client "hello socket"',client)
finally:
    stop(echo)

chat = start("./chat","server")
peers = []
try:
    first = line(chat)
    for _ in range(2):
        peer = start("./chat", "client")
        peers.append(peer)
        assert line(peer) == "ready"
    a,b = peers
    a.stdin.write("hello from A\n")
    a.stdin.flush()
    to_b = line(b)
    b.stdin.write("reply from B\n")
    b.stdin.flush()
    to_a = line(a)
    assert to_b == "[client 1] hello from A"
    assert to_a == "[client 2] reply from B"
    journal("06_chat","[Server] $ ./chat server",first,
            "[A] $ ./chat client","ready","[B] $ ./chat client","ready",
            "[A] typed: hello from A",f"[B] received: {to_b}",
            "[B] typed: reply from B",f"[A] received: {to_a}")
finally:
    for p in peers:
        stop(p)
    stop(chat)

http = start("./http_server")
try:
    entries = ["$ ./http_server", line(http)]
    for extra, target, expected in [
        ([], "/", "<h1>Lab3 HTTP server</h1>"),
        (["-d","message=hello"], "/submit", "message=hello"),
        ([], "/cgi-bin/echo?name=lab3", "CGI method=GET\nquery=name=lab3"),
        (["-d","message=hello"], "/cgi-bin/echo", "CGI method=POST\nbody=message=hello"),
        ([], "/missing", "404 Not Found")
    ]:
        cmd = ["curl","-sS","-i","--max-time","8",*extra,"http://127.0.0.1:8080"+target]
        output = run(*cmd)
        assert expected in output and output.startswith("HTTP/1.1 404" if target == "/missing" else "HTTP/1.1 200")
        entries.extend(["", "$ "+shlex.join(cmd), output])
    journal("07_http", *entries)
finally:
    stop(http)
print("ALL CORE CHECKS PASSED")
