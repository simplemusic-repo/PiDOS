#!/usr/bin/env python3
"""btradio.py PORT -- plays the Pi's Bluetooth radio and one PS4 controller, for QEMU:
   qemu-system-aarch64 -M raspi3b ... -serial tcp:127.0.0.1:PORT,server=on,wait=on
   Commands on stdin: "pad XX.. " = the 9 bytes after A1 01, "back" = the controller connects by itself."""
import socket, struct, sys, threading, time, os
s = None
for _ in range(50):
    try: s = socket.create_connection(('127.0.0.1', int(sys.argv[1]))); break
    except OSError: time.sleep(0.2)
s.settimeout(None); lock = threading.Lock()
PAD = bytes.fromhex('112233445566'); H = 0x0b; key = None; chan = {}; cmds = 0
def say(*a): print('[radio]', *a, flush=True)
def out(b):
    with lock: s.sendall(b)
def ev(code, p): out(bytes([4, code, len(p)]) + p)
def cc(op, p=b'\0'): ev(0x0e, bytes([1]) + struct.pack('<H', op) + p)
def cs(op, st=0): ev(0x0f, bytes([st, 1]) + struct.pack('<H', op))
def l2(cid, p): out(b'\2' + struct.pack('<HHHH', H | 0x2000, len(p) + 4, len(p), cid) + p)
def sig(code, i, p): l2(1, bytes([code, i]) + struct.pack('<H', len(p)) + p)
sid = 100
def command(op, p):
    global key, cmds
    cmds += 1
    if op == 0x1001: cc(op, bytes([0, 9, 0, 0, 9, 0x0f, 0, 0x06, 0x66]))
    elif op == 0x1009: cc(op, b'\0' + bytes(6))
    elif op == 0x1005: cc(op, b'\0' + struct.pack('<HBHH', 1021, 64, 8, 1))
    elif op == 0x0401:
        cs(op); time.sleep(1); n = b'Wireless Controller'
        ev(0x2f, b'\1' + PAD + b'\1\0' + bytes([0x08, 0x25, 0]) + b'\0\0' + b'\xc8' + (bytes([len(n) + 1, 9]) + n).ljust(240, b'\0'))
        ev(0x01, b'\0')
    elif op == 0x0405 or op == 0x0409: cs(op); ev(0x03, b'\0' + struct.pack('<H', H) + PAD + b'\1\0'); say('connected')
    elif op == 0x0411:
        cs(op); ev(0x17, PAD)
    elif op == 0x040c: cc(op, b'\0' + PAD); ev(0x31, PAD)
    elif op == 0x040b: cc(op, b'\0' + PAD); say('known key', 'right' if p[6:] == key else 'WRONG'); ev(0x06, b'\0' + struct.pack('<H', H))
    elif op == 0x042b: cc(op, b'\0' + PAD); ev(0x33, PAD + bytes(4))
    elif op == 0x042c:
        cc(op, b'\0' + PAD); key = os.urandom(16); ev(0x18, PAD + key + b'\4'); ev(0x06, b'\0' + struct.pack('<H', H)); say('paired')
    elif op == 0x0413: cs(op); ev(0x08, b'\0' + struct.pack('<H', H) + b'\1')
    elif op >> 10 == 8 or op == 0x0c6d: cc(op, b'\1')       # a radio without LE
    else: cc(op)
def acl(p):
    global sid
    ev(0x13, b'\1' + struct.pack('<HH', H, 1))
    n, cid = struct.unpack('<HH', p[:4]); d = p[4:4 + n]
    if cid != 1: say('to the pad', d[:14].hex()); return
    code, i, ln = struct.unpack('<BBH', d[:4]); q = d[4:]
    if code == 2:
        psm, scid = struct.unpack('<HH', q[:4]); mine = 0x70 + psm; chan[psm] = scid
        sig(3, i, struct.pack('<HHHH', mine, scid, 0, 0)); sid += 1; sig(4, sid, struct.pack('<HH', scid, 0))
        say('channel %x' % psm)
    elif code == 3: psm = {0x81: 0x11, 0x83: 0x13}[struct.unpack('<HH', q[:4])[1]]; chan[psm] = struct.unpack('<H', q[:2])[0]; say('channel %x by the pad' % psm)
    elif code == 4:
        dcid = struct.unpack('<H', q[:2])[0]; psm = dcid - 0x70; sig(5, i, struct.pack('<HHH', chan[psm], 0, 0))
        if psm not in mine_cfg: mine_cfg.add(psm); sid += 1; sig(4, sid, struct.pack('<HH', chan[psm], 0))
mine_cfg = set()
def reader():
    b = b''
    while True:
        d = s.recv(4096)
        if not d: say('end'); os._exit(0)
        b += d
        while b:
            if b[0] == 1 and len(b) >= 4 and len(b) >= 4 + b[3]: n = 4 + b[3]; command(b[1] | b[2] << 8, b[4:n])
            elif b[0] == 2 and len(b) >= 5 and len(b) >= 5 + (b[3] | b[4] << 8): n = 5 + (b[3] | b[4] << 8); acl(b[5:n])
            elif b[0] in (1, 2): break
            else: n = 1; sys.stderr.buffer.write(b[:1]); sys.stderr.flush()          # still the log
            b = b[n:]
threading.Thread(target=reader, daemon=True).start()
for l in sys.stdin:
    l = l.split()
    if l[0] == 'pad': l2(chan[0x13], b'\xa1\1' + bytes.fromhex(l[1]).ljust(9, b'\0'))
    elif l[0] == 'back': mine_cfg.clear(); ev(0x05, b'\0' + struct.pack('<H', H) + b'\x13'); time.sleep(1); ev(0x04, PAD + bytes([8, 0x25, 0]) + b'\1')
    elif l[0] == 'open':
        for psm in (0x11, 0x13): sid += 1; sig(2, sid, struct.pack('<HH', psm, 0x70 + psm)); time.sleep(1)
    elif l[0] == 'cmds': say('commands', cmds)
