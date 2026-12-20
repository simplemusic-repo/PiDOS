#!/usr/bin/env python3
"""A DOS program of random 486 and 487 instructions that prints one checksum.

  random_com.py SEED > r.asm && nasm -f bin -o R.COM r.asm

The checksum covers the registers, the flags and 64 KB of memory. It has to be
the same with the recompiler on the Pi (or under qemu-aarch64) as with the
recompiler switched off.
"""
import random,sys
seed=int(sys.argv[1]); R=random.Random(seed); o=[]
p=o.append
r32=['eax','ecx','edx','ebx','esi','edi','ebp']; r16=['ax','cx','dx','bx','si','di','bp']; r8=['al','cl','dl','bl','ah','ch','dh','bh']
p('org 100h\ncpu 486\nfninit\nmov ax,cs\nadd ax,1800h\nmov ds,ax\nmov es,ax\ncld')
p('xor edi,edi\nmov eax,%d\nfill: mov [di],eax\nimul eax,eax,1103515245\nadd eax,12345\nadd di,4\njnz fill'%(seed*77+1))
# floats at 0xc000
p('mov di,0c000h\nfl: mov eax,[di]\nand eax,807fffffh\nor eax,3f800000h\nmov [di],eax\nadd di,4\ncmp di,0c400h\njb fl')
p('mov di,0c400h\nfd: mov eax,[di+4]\nand eax,800fffffh\nor eax,3ff00000h\nmov [di+4],eax\nadd di,8\ncmp di,0c800h\njb fd')
p('xor eax,eax\nmov [cs:crc],eax')
N=170
for i in range(N):
    p('mov word [cs:cnt],%d\ncall t%d'%(R.choice([12,30,60]),i))
p('''mov eax,[cs:crc]
xor ebx,ebx
sm: rol eax,5
add eax,[bx]
add bx,4
jnz sm
xor bx,bx
mov ds,bx
mov [4f0h],eax
mov dword [4f4h],444e4521h
mov cx,8
pr: rol eax,4
push ax
and al,15
add al,'0'
cmp al,'9'
jbe p1
add al,7
p1: mov dl,al
mov ah,2
push eax
push cx
int 21h
pop cx
pop eax
pop ax
loop pr
mov ax,4c00h
int 21h
crc: dd 0
cnt: dw 0''')
def mem(sz):
    d=R.choice([0,0,1,2,3,4,8,12,100,0x800])
    k=R.randrange(5)
    if R.random()<.8: d&=~(sz-1)
    return R.choice(['[bx+%d]'%d,'[si+%d]'%d,'[bx+si+%d]'%d,'[ebx+%d]'%d,'[esi*1+ebx+%d]'%d,'[0x%x]'%(0x1000+d+R.randrange(64)*4)])
for i in range(N):
    p('align 16\nt%d:\nmov eax,%d\nmov ecx,%d\nmov edx,%d\nmov edi,%d\nmov ebp,%d'%((i,)+tuple(R.getrandbits(31) for _ in range(5))))
    p('mov ebx,%d\nmov esi,%d'%(R.randrange(0x1000)*4,R.randrange(0x1000)*4))
    p('l%d:'%i)
    lab=0; open_=[]
    g32=['eax','ecx','edx','edi','ebp']; g16=['ax','cx','dx','di','bp']; g8=['al','cl','dl','ah','ch','dh']
    fp=R.random()<.45; depth=0
    for k in range(R.randrange(8,34)):
        s=R.choice([4,4,4,2,1]); g={4:g32,2:g16,1:g8}[s]; sn={4:'dword',2:'word',1:'byte'}[s]
        c=R.randrange(22); a=R.choice(g); b=R.choice(g)
        imm=R.choice([1,3,0x7f,0x80,R.getrandbits(8*s-1)])&((1<<(8*s))-1)
        alu=R.choice(['add','sub','adc','sbb','and','or','xor','cmp','add','sub','cmp'])
        if c<4: p('%s %s,%s'%(alu,a,b))
        elif c<6: p('%s %s,%s %d'%(alu,a,sn,imm))
        elif c<8: p('%s %s,%s'%(alu,a,mem(s)))
        elif c<10: p('%s %s,%s'%(alu,mem(s),a))
        elif c==10: p('mov %s,%s'%(a,mem(s)))
        elif c==11: p('mov %s,%s'%(mem(s),a))
        elif c==12: p('mov %s %s,%d'%(sn,mem(s),imm))
        elif c==13: p('%s %s'%(R.choice(['inc','dec','neg','not']),a))
        elif c==14: p('%s %s,%d'%(R.choice(['shl','shr','sar','rol','ror']),a,R.randrange(1,8*s)))
        elif c==15: p('%s %s,cl'%(R.choice(['shl','shr','sar']),a))
        elif c==16: p('%s %s,%s'%(R.choice(['movzx','movsx']),R.choice(g32),R.choice(g8+g16)))
        elif c==17: p('lea %s,[%s+%s*%d+%d]'%(R.choice(g32),R.choice(g32),R.choice(g32),R.choice([1,2,4,8]),R.randrange(5000)))
        elif c==18: p('imul %s,%s'%(R.choice(g32),R.choice(g32)))
        elif c==19: p('set%s %s'%(R.choice(['c','nc','z','nz','s','ns','o','no','be','a','l','ge','le','g','p','np']),R.choice(g8)))
        elif c==20:
            x=R.choice(g32);y=R.choice(g32); p('push %s\npush %s\npop %s\npop %s'%(x,y,x,y))
        else:
            p('j%s t%d_%d'%(R.choice(['c','nc','z','nz','s','ns','o','no','be','a','l','ge','le','g']),i,lab)); open_.append(lab); lab+=1
        if open_ and R.random()<.3: p('t%d_%d:'%(i,open_.pop(0)))
        if fp and R.random()<.5:
            f=R.randrange(11)
            if depth<5 and (f<3 or depth<2):
                p(R.choice(['fld dword [0x%x]'%(0xc000+R.randrange(256)*4),'fld qword [0x%x]'%(0xc400+R.randrange(128)*8),'fild word [0x%x]'%(0x2000+R.randrange(99)*2),'fld1']) if not open_ else 'nop')
                if not open_ : depth+=1
            elif depth>=2 and not open_:
                if f<6: p('%s dword [0x%x]'%(R.choice(['fadd','fmul','fsub','fsubr']),0xc000+R.randrange(256)*4))
                elif f==6: p(R.choice(['fxch st1','fadd st0,st1','fmul st1,st0','fchs','fabs']))
                elif f==7: p(R.choice(['faddp st1,st0','fmulp st1,st0'])); depth-=1
                elif f==8: p('fstp %s [0x%x]'%(R.choice(['dword','qword']),0xd000+R.randrange(200)*8)); depth-=1
                elif f==9: p('fistp dword [0x%x]'%(0xd800+R.randrange(200)*8)); depth-=1
                else: p('fcom st1\nfnstsw ax\nand ax,4500h')
    for l in open_: p('t%d_%d:'%(i,l))
    while depth: p('fstp qword [0x%x]'%(0xd000+R.randrange(200)*8)); depth-=1
    p('pushf\npop word [cs:fl%d]\nadd ebx,4\nand ebx,3ffch\nxor esi,0x24\nand esi,3ffch'%i)
    p('xor [cs:crc],eax\nrol dword [cs:crc],3\nadd [cs:crc],ecx\nxor [cs:crc],edx\nadd [cs:crc],edi\nxor [cs:crc],ebp')
    p('mov ax,[cs:fl%d]\nand ax,8c5h\nxor [cs:crc],ax'%i)
    p('and eax,0ffffffh\nand edi,7fffffffh')
    p('dec word [cs:cnt]\njnz near l%d\nret\nfl%d: dw 0'%(i,i))
print('\n'.join(o))
