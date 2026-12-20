#!/usr/bin/env python3
"""Like random_com.py, with nothing but 487 instructions and a fault now and then.

  random_fpu.py SEED > r.asm && nasm -f bin -o F.COM r.asm

Many FXCH, copies on the stack, 64-bit integers, and operands that begin below
and end above 64 KB: the handler of the fault adds the whole state of the 487
to the checksum, repairs the address and lets the instruction run again.
"""
import random, sys
R = random.Random(int(sys.argv[1])); o = []; p = o.append
p('''org 100h
cpu 486
fninit
mov ax,cs
add ax,1800h
mov ds,ax
mov es,ax
cld
xor edi,edi
mov eax,%d
fill: mov [di],eax
imul eax,eax,1103515245
add eax,12345
add di,4
jnz fill
mov di,0
fl: mov eax,[di]
and eax,807fffffh
or eax,3f800000h
mov [di],eax
add di,4
cmp di,400h
jb fl
fd: mov eax,[di+4]
and eax,800fffffh
or eax,3ff00000h
mov [di+4],eax
add di,8
cmp di,800h
jb fd
fq: mov dword [di+4],0
sar dword [di],7
add di,8
cmp di,0c00h
jb fq
push ds
xor ax,ax
mov ds,ax
mov eax,[13*4]
mov [cs:old],eax
mov word [13*4],fault
mov [13*4+2],cs
pop ds
xor ebp,ebp''' % (int(sys.argv[1]) * 77 + 1))
N = 120
for i in range(N):
    p(f'mov word [cs:cnt],{R.choice([12, 40])}\ncall t{i}')
p('''push ds
xor ax,ax
mov ds,ax
mov eax,[cs:old]
mov [13*4],eax
pop ds
xor ebx,ebx
mov eax,ebp
sm: rol eax,5
add eax,[bx]
add bx,4
jnz sm
mov cx,8
mov ebx,eax
hx: rol ebx,4
mov al,bl
and al,15
add al,'0'
cmp al,'9'
jbe hy
add al,7
hy: mov ah,0eh
push bx
mov bx,7
int 10h
pop bx
loop hx
mov ah,9
mov dx,nl
push cs
pop ds
int 21h
mov ax,4c00h
int 21h
nl: db '.',13,10,'$'
fault: pushad
push ds
push es
push cs
pop es
push cs
pop ds
mov di,state
fnsave [di]
frstor [di]
mov dword [di+12],0   ; the pointers
mov dword [di+16],0
mov dword [di+20],0
mov dword [di+24],0
mov cx,27
add di,0
xor eax,eax
fa: rol eax,3
add eax,[di]
add di,4
loop fa
add ebp,eax
pop es
pop ds
mov [cs:keep],ebp
popad
mov ebp,[cs:keep]
mov si,[cs:good]
iret
keep: dd 0
good: dw 0
old: dd 0
cnt: dw 0
align 4
state: times 128 db 0''')
for i in range(N):
    p(f't{i}:')
    p(f'mov si,{R.randrange(0, 60) * 8}\nmov di,{3072 + R.randrange(0, 800) * 8}')
    p(f'l{i}:')
    d = 0                                       # how deep the stack is
    for _ in range(R.choice([6, 14, 26])):
        k = R.random()
        if d < 2 or (d < 6 and k < .22):
            t = R.random()
            if t < .12 and d:                   # an operand over the end of the segment
                p(f'mov word [cs:good],{R.randrange(0, 64) * 8}\nmov si,0fffeh')
                p(R.choice(['fadd dword [si]', 'fmul dword [si]', 'fst dword [si]', 'fsub dword [si]']))
                p(f'mov si,{R.randrange(0, 60) * 8}')
                continue
            if t < .5: p(f'fld dword [si+{R.randrange(0, 64) * 4}]')
            elif t < .7: p(f'fld qword [{1024 + R.randrange(0, 127) * 8}]')
            elif t < .85: p(f'fild qword [{2048 + R.randrange(0, 127) * 8}]')
            elif t < .92: p(f'fild word [si+{R.randrange(0, 64)}]')
            elif d: p(f'fld st{R.randrange(0, d)}')
            else: p('fld1')
            d += 1
            continue
        i2 = R.randrange(1, d)
        if k < .48: p(f'fxch st{i2}')
        elif k < .62: p(f'{R.choice(["fadd", "fsub", "fsubr", "fmul"])} st0,st{i2}')
        elif k < .72: p(f'{R.choice(["fadd", "fsub", "fmul"])} st{i2},st0')
        elif k < .80: p(f'{R.choice(["faddp", "fsubp", "fmulp"])} st{i2},st0'); d -= 1
        elif k < .84: p(f'fst st{i2}')
        elif k < .88: p(f'fstp st{i2}'); d -= 1
        elif k < .92: p(f'fstp dword [di+{R.randrange(0, 60) * 4}]'); d -= 1
        elif k < .95: p(f'fstp qword [di+{R.randrange(0, 60) * 4}]'); d -= 1
        elif k < .97: p(f'fistp qword [di+{R.randrange(0, 60) * 4}]'); d -= 1
        else: p(R.choice(['fchs', 'fabs', 'fadd dword [si+16]', f'fcom st{i2}\nfnstsw ax\nand ax,4500h\nadd bp,ax']))
    while d:
        p(R.choice(['fstp dword', 'fstp qword', 'fistp qword']) + f' [di+{R.randrange(0, 60) * 4}]'); d -= 1
    p(f'add si,8\nand si,1f8h\nadd di,{R.choice([8, 24])}\njns n{i}\nmov di,3072\nn{i}:\ndec word [cs:cnt]\njnz l{i}\nret')
print('\n'.join(o))
