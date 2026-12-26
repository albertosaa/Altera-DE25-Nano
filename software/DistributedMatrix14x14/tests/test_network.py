"""Integração TCP real em loopback, sem placas e sem acessar /dev/mem."""
from pathlib import Path
import select
import socket
import struct
import subprocess
import threading
import time

ROOT = Path(__file__).resolve().parents[1]
ALICE = str(ROOT / "build/native/alice")
BOB = str(ROOT / "build/native/bob")
MAGIC = 0x4D31344E


def port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def start_bob(p, once=True):
    args = [BOB, "--backend", "cpu", "--listen", "127.0.0.1", "--port", str(p), "--timeout", "2"]
    if once:
        args += ["--once"]
    proc = subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    ready, _, _ = select.select([proc.stdout], [], [], 5)
    if not ready or "aguardando" not in proc.stdout.readline():
        proc.kill()
        raise AssertionError("Bob não iniciou")
    return proc


def alice(p, seed=1):
    return subprocess.run([ALICE, "--backend", "cpu", "--bob", "127.0.0.1", "--port", str(p),
                           "--seed", str(seed), "--timeout", "2"], capture_output=True, text=True, timeout=10)


def receive(s, n):
    data = b""
    while len(data) < n:
        chunk = s.recv(n - len(data))
        assert chunk, "EOF inesperado"
        data += chunk
    return data


def finish(proc, expected=0):
    stdout, stderr = proc.communicate(timeout=10)
    assert proc.returncode == expected, (proc.returncode, stdout, stderr)


def test_jobs():
    p = port()
    proc = start_bob(p, once=False)
    try:
        for seed in [0, 1, 2026, 4294967295]:
            result = alice(p, seed)
            assert result.returncode == 0, (result.stdout, result.stderr)
            assert "196 resultados coincidem" in result.stdout
            assert "CPU (emulação)" in result.stdout
            assert "ciclos Alice=0, Bob=0" in result.stdout
    finally:
        proc.terminate()
        proc.communicate(timeout=5)


def test_fragmented():
    # Um cliente de teste escreve em fragmentos pequenos: TCP não preserva
    # as fronteiras de send. Todos os valores devem continuar corretos.
    p = port()
    proc = start_bob(p)
    try:
        with socket.create_connection(("127.0.0.1", p), timeout=3) as s:
            a = [i - 49 for i in range(98)]
            b = [32767 if i % 2 else -32768 for i in range(196)]
            payload = struct.pack("!I294h", 1, *a, *b)
            packet = struct.pack("!6I", MAGIC, 1, 1, 73, len(payload), 14) + payload
            for i in range(0, len(packet), 3):
                s.sendall(packet[i:i + 3])
            for r in range(2):
                header = struct.unpack("!6I", receive(s, 24))
                assert header == (MAGIC, 1, 2, 73, 8, 14), header
                assert struct.unpack("!2I", receive(s, 8)) == (r, 2)
                go = struct.pack("!7I", MAGIC, 1, 3, 73, 4, 14, r)
                for byte in go:
                    s.sendall(bytes([byte]))
            h = struct.unpack("!6I", receive(s, 24))
            assert h == (MAGIC, 1, 4, 73, 808, 14), h
            body = receive(s, 808)
            got = struct.unpack("!98q", body[24:])
            expected = [sum(a[14*i+k] * b[14*k+j] for k in range(14)) for i in range(7) for j in range(14)]
            assert list(got) == expected
        finish(proc)
    finally:
        if proc.poll() is None:
            proc.kill(); proc.communicate()


def test_bad_version():
    p = port(); proc = start_bob(p)
    try:
        with socket.create_connection(("127.0.0.1", p), timeout=3) as s:
            s.sendall(struct.pack("!6I", MAGIC, 99, 1, 13, 0, 14))
            h = struct.unpack("!6I", receive(s, 24))
            assert h[2] == 5
            receive(s, h[4])
        finish(proc, 1)
    finally:
        if proc.poll() is None:
            proc.kill(); proc.communicate()


def test_wrong_result():
    # Alice deve detectar dados incorretos, mesmo quando o transporte é válido.
    with socket.socket() as listener:
        listener.bind(("127.0.0.1", 0)); listener.listen(1)
        p = listener.getsockname()[1]
        errors = []

        def fake_bob():
            try:
                s, _ = listener.accept()
                with s:
                    s.settimeout(3)
                    h = struct.unpack("!6I", receive(s, 24)); receive(s, h[4]); job = h[3]
                    for r in range(2):
                        s.sendall(struct.pack("!8I", MAGIC, 1, 2, job, 8, 14, r, 2))
                        h2 = struct.unpack("!6I", receive(s, 24)); receive(s, h2[4])
                    body = struct.pack("!2I2Q98q", 2, 0, 0, 0, *([0]*98))
                    s.sendall(struct.pack("!6I", MAGIC, 1, 4, job, len(body), 14) + body)
            except Exception as exc:
                errors.append(exc)
        thread = threading.Thread(target=fake_bob, daemon=True); thread.start()
        result = alice(p, 123)
        thread.join(timeout=5)
        assert not thread.is_alive() and not errors, errors
        assert result.returncode != 0 and "FALHA em C[" in result.stderr, result


def test_disconnect_and_timeout():
    for disconnect in [True, False]:
        p = port(); proc = start_bob(p)
        try:
            with socket.create_connection(("127.0.0.1", p), timeout=4) as s:
                if disconnect:
                    s.sendall(b"M1")
                else:
                    s.sendall(struct.pack("!6I", MAGIC, 1, 1, 1, 592, 14))
                    time.sleep(2.5)
            finish(proc, 1)
        finally:
            if proc.poll() is None:
                proc.kill(); proc.communicate()


def test_mixed_backends():
    # Um Bob de teste anuncia FPGA, enquanto Alice está explicitamente em CPU.
    # Alice deve parar antes de enviar GO, evitando validar um ensaio misto.
    with socket.socket() as listener:
        listener.bind(("127.0.0.1", 0)); listener.listen(1)
        p = listener.getsockname()[1]
        errors = []

        def fake_bob():
            try:
                s, _ = listener.accept()
                with s:
                    s.settimeout(3)
                    h = struct.unpack("!6I", receive(s, 24)); receive(s, h[4])
                    s.sendall(struct.pack("!8I", MAGIC, 1, 2, h[3], 8, 14, 0, 1))
                    assert s.recv(1) == b""
            except Exception as exc:
                errors.append(exc)
        thread = threading.Thread(target=fake_bob, daemon=True); thread.start()
        result = alice(p)
        thread.join(timeout=5)
        assert not thread.is_alive() and not errors, errors
        assert result.returncode != 0 and "mesmo backend" in result.stderr


test_jobs()
test_fragmented()
test_bad_version()
test_wrong_result()
test_disconnect_and_timeout()
test_mixed_backends()
print("TCP: jobs sucessivos, fragmentação, versão inválida, resultado incorreto, EOF, timeout e backends mistos corretos.")
