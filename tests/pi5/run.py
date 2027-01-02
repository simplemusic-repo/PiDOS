#!/usr/bin/env python3
"""Boot PiDOS in the stand-in for a Pi 5 (pi5test.c, QEMU 8.2.2 with qemu-8.2.2.patch and pi5test.c in hw/arm,
   its path in QEMU5).
   run.py image.img outdir [keep] step...   steps as in scripts/qemu-run.py
   environment: PI5_C (older stepping), PI5_NOFB, PI5_DEAD (lists are not taken), PI5_32 (32 bit picture)"""
import os, shutil, socket, subprocess, sys, time
img, out, steps = sys.argv[1], sys.argv[2], sys.argv[3:]
here = os.path.dirname(os.path.abspath(__file__)); root = here + '/../..'
Q = os.environ.get('QEMU5', root + '/work/qemu5/qemu-system-aarch64')
os.makedirs(out, exist_ok=True)
sd, mon, log = out + '/sd.img', out + '/mon', out + '/serial.log'
if steps and steps[0] == 'keep': steps = steps[1:]
else: shutil.copy(img, sd); os.truncate(sd, 1 << 30)
if os.path.exists(mon): os.remove(mon)
E = os.environ
tree = 'bcm2712-rpi-5-b.dtb' if 'PI5_C' in E else E.get('PI5_TREE', 'bcm2712-rpi-500.dtb')
subprocess.check_call([here + '/mkdtb.sh', root + '/work/firmware/' + tree, out + '/t.dtb', *(('3840', '2160') if 'PI5_4K' in E else ('1920', '1080')), '32' if 'PI5_32' in E else '16'] + (['nofb'] if 'PI5_NOFB' in E else []))
if 'RADIO' in E:       # the radio of tests/btradio.py, its messages in radio.txt; "pad:XX.." and "back" are steps then
    rq = ['-serial', 'tcp:127.0.0.1:' + E['RADIO'] + ',server=on,wait=on']
    rp = subprocess.Popen([sys.executable, root + '/tests/btradio.py', E['RADIO']], stdin=subprocess.PIPE, stdout=open(out + '/radio.txt', 'w'), text=True)
else: rq = []
q = subprocess.Popen([Q, '-M', 'pi5test', '-kernel', E.get('KERNEL', root + '/work/build/rpi5/kernel_2712.img'), '-dtb', out + '/t.dtb',
    '-drive', f'file={sd},if=sd,format=raw', '-serial', 'file:' + log, '-display', 'none', '-d', 'unimp,guest_errors', '-D', out + '/qemu.log',
    '-monitor', f'unix:{mon},server,nowait', '-device', 'usb-kbd', '-device', 'usb-mouse'] + rq + E.get('QX', '').split())
for _ in range(50):
    if os.path.exists(mon): break
    time.sleep(0.1)
s = socket.socket(socket.AF_UNIX); s.connect(mon)
def cmd(c): s.send(c.encode() + b'\n'); time.sleep(0.3)
for st in steps:
    try: time.sleep(float(st)); continue
    except ValueError: pass
    if st == 'back' or st.startswith('pad:'): rp.stdin.write(st.replace(':', ' ') + '\n'); rp.stdin.flush(); time.sleep(0.5); continue
    if st.startswith('mon:'):          # a command of QEMU's monitor, its answer
        s.setblocking(False)
        try:
            while s.recv(65536): pass
        except BlockingIOError: pass
        cmd(st[4:]); print(s.recv(65536).decode(errors='replace')); s.setblocking(True); continue
    if st.startswith('shot:'): cmd(f'screendump {out}/{st[5:]}.ppm'); time.sleep(0.5)
    else: cmd('sendkey ' + st + ' 120')
cmd('quit'); q.wait(10)
if rq: rp.kill()
print(open(log, errors='replace').read())
