#!/usr/bin/env python3
"""Функциональные и аварийные проверки отдельно от программы на C."""
import concurrent.futures
import os
from pathlib import Path
import signal
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
PARENT = ROOT / 'bin/parent'
IS_SHM = (ROOT / 'src/ipc.c').exists()
passed = 0

def done(name):
    global passed
    passed += 1
    print('PASS:', name, flush=True)

def run(data, args=(), **kwargs):
    return subprocess.run([str(PARENT), *args], input=data,
                          capture_output=True, timeout=15, **kwargs)

def check(name, data, expected):
    r = run(data)
    assert r.returncode == 0 and r.stdout == expected, (name, r.returncode, r.stderr, r.stdout[:100])
    done(name)

check('ASCII and several lines', b'hello   world\nfoo  bar\n', b'HELLO WORLD\nFOO BAR\n')
check('Russian UTF-8 and yo', 'привет   ёжик\nя  щука'.encode(), 'ПРИВЕТ ЁЖИК\nЯ ЩУКА'.encode())
check('spaces, tabs, CRLF and blank lines', b'  a   \t  b\r\n\n  ', b' A \t B\r\n\n ')
check('empty input', b'', b'')
check('no final newline', b'abc  xyz', b'ABC XYZ')
check('other Unicode unchanged', 'café  Ω  😀\n'.encode(), 'CAFé Ω 😀\n'.encode())
check('unfinished UTF-8 byte at EOF', b'a  \xd1', b'A \xd1')
check('spaces across chunk boundary', b'a' * 8191 + b' ' * 20000 + b'b', b'A' * 8191 + b' B')
check('Russian letter across chunk boundary', b'x' * 8191 + 'ёжик  мир'.encode(), b'X' * 8191 + 'ЁЖИК МИР'.encode())
check('2 MB input without deadlock', b'x' * 1000000 + b' ' * 20000 + b'z' * 1000000,
      b'X' * 1000000 + b' ' + b'Z' * 1000000)
with tempfile.TemporaryDirectory() as td:
    r = run(b'hello  world', cwd=td)
    assert r.returncode == 0 and r.stdout == b'HELLO WORLD', r.stderr
done('start from another directory')
with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:
    values = [(f'run {i}   привет\n' * 2000).encode() for i in range(8)]
    for i, r in enumerate(pool.map(run, values)):
        assert r.returncode == 0 and r.stdout == (f'RUN {i} ПРИВЕТ\n' * 2000).encode()
done('8 independent instances')

def signature(pid):
    return f'oslab3_{os.getuid()}_{pid}_'

def resources(pid):
    return [x for x in os.listdir('/dev/shm') if signature(pid) in x] if IS_SHM else []

def children(pid):
    try:
        return [int(x) for x in Path(f'/proc/{pid}/task/{pid}/children').read_text().split()]
    except FileNotFoundError:
        r = subprocess.run(['ps','-o','pid=','--ppid',str(pid)], capture_output=True, text=True)
        return [int(x) for x in r.stdout.split()]

def start():
    p = subprocess.Popen([str(PARENT)], stdin=subprocess.PIPE,
                         stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    deadline = time.monotonic() + 3
    while len(children(p.pid)) != 2 and p.poll() is None and time.monotonic() < deadline:
        time.sleep(.01)
    return p

def stop(p):
    if p.poll() is None:
        p.send_signal(signal.SIGINT)
    try: p.communicate(timeout=5)
    except subprocess.TimeoutExpired:
        for c in children(p.pid): os.kill(c, signal.SIGKILL)
        p.kill(); p.communicate()

p = start()
try:
    ids = children(p.pid)
    assert len(ids) == 2, ids
    names = {Path(f'/proc/{c}/comm').read_text().strip() for c in ids}
    # comm может ещё быть parent между fork и exec.
    deadline = time.monotonic() + 3
    while names != {'child1', 'child2'} and time.monotonic() < deadline:
        time.sleep(.01)
        names = {Path(f'/proc/{c}/comm').read_text().strip() for c in ids}
    assert names == {'child1','child2'}, names
    if IS_SHM: assert len(resources(p.pid)) == 7, resources(p.pid)
    p.communicate(b'a  b\n', timeout=5)
    assert p.returncode == 0 and not resources(p.pid)
finally: stop(p)
done('two separate child executables' + (' and seven IPC objects cleaned up' if IS_SHM else ''))

for sig in (signal.SIGINT, signal.SIGTERM):
    p = start()
    try:
        ids = children(p.pid)
        p.send_signal(sig)
        # Не закрываем stdin до wait: иначе EOF маскирует ошибку обработки сигнала.
        p.wait(timeout=4)
        assert p.returncode != 0
        assert not resources(p.pid), resources(p.pid)
        assert all(not Path(f'/proc/{c}').exists() for c in ids)
    finally: stop(p)
    done(f'{sig.name} during idle input: cleanup and child reaping')

for name in ('child1', 'child2'):
    child = ROOT / 'bin' / name
    hidden = child.with_suffix('.hidden')
    child.rename(hidden)
    p = None
    try:
        p = subprocess.Popen([str(PARENT)], stdin=subprocess.PIPE,
                             stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        p.wait(timeout=4)  # stdin открыт, но данные не поступают
        assert p.returncode != 0 and not resources(p.pid)
    finally:
        if p is not None: stop(p)
        hidden.rename(child)
    done(f'missing {name} with idle stdin')

p = start()
try:
    ids = children(p.pid)
    os.kill(ids[0], signal.SIGKILL)
    p.wait(timeout=4)
    assert p.returncode != 0 and not resources(p.pid)
    assert all(not Path(f'/proc/{c}').exists() for c in ids)
finally: stop(p)
done('child crash with idle stdin')

with open('/dev/full','wb') as f:
    r = subprocess.run([str(PARENT)], input=b'abc', stdout=f, stderr=subprocess.PIPE, timeout=5)
assert r.returncode != 0 and not resources(r.pid if hasattr(r,'pid') else -1)
done('output error /dev/full')

# Детерминированно заставляем read вернуть отдельные части UTF-8.
p = subprocess.Popen([str(ROOT/'bin/child1')], stdin=subprocess.PIPE,
                     stdout=subprocess.PIPE, stderr=subprocess.PIPE) if not IS_SHM else None
if p:
    try:
        p.stdin.write(b'abc \xd1'); p.stdin.flush(); time.sleep(.03)
        out, err = p.communicate(b'\x91  z', timeout=5)
        assert p.returncode == 0 and out == 'ABC Ё  Z'.encode(), (out,err)
    finally: stop(p)
    done('UTF-8 split between two writes')
if IS_SHM:
    r = run(b'', ['--wrong'])
    assert r.returncode == 2
    done('invalid command line')
print(f'All {passed} tests passed.')
