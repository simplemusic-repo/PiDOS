; PDBENCH.COM -- speed test for PiDOS. nasm -f bin -o pdbench.com pdbench.asm
; Every test runs for 18 ticks of the PC clock. Points: 486DX2-66 = 100.
; The last column compares the PC clock with the clock of the Pi (port 404h):
; below 100 % the Pi can not keep up.
	cpu 486
	org 100h
TICKS	equ 18

start:	mov dx, hello
	call print
	fninit
	mov si, tests
.next:	mov bx, [si]			; name
	test bx, bx
	jz .sum
	mov dx, bx
	call print
	mov ax, [si+2]
	mov [proc], ax
	push si
	call measure
	pop si
	; points = count * 100 / reference
	mov eax, [count]
	mov ecx, 100
	mul ecx
	mov ecx, [si+4]
	shr ecx, 1
	add eax, ecx
	adc edx, 0
	div dword [si+4]
	add [total], eax
	inc dword [number]
	mov cx, 7
	call number_out
	mov dx, gap
	call print
	mov eax, [speed]
	cmp eax, -1
	je .nospeed
	mov cx, 6
	call number_out
	mov dx, percent
	call print
	mov eax, [speed]
	cmp eax, [worst]
	jae .nospeed
	mov [worst], eax
.nospeed:
	cmp byte [raw], 0
	je .line
	mov eax, [count]
	mov cx, 12
	call number_out
.line:	mov dx, crlf
	call print
	add si, 8
	jmp .next
.sum:	mov dx, sumtext
	call print
	mov eax, [total]
	xor edx, edx
	div dword [number]
	mov cx, 7
	call number_out
	mov dx, gap
	call print
	mov eax, [worst]
	cmp eax, 0x7fffffff
	je .end
	mov cx, 6
	call number_out
	mov dx, percent
	call print
.end:	mov dx, bye
	call print
	mov ax, 4C00h
	int 21h

print:	mov ah, 9
	int 21h
	ret

; eax right aligned in cx columns
number_out:
	pushad
	mov di, buffer+14
	mov byte [di], '$'
	mov ebx, 10
.digit:	xor edx, edx
	div ebx
	add dl, '0'
	dec di
	mov [di], dl
	dec cx
	test eax, eax
	jnz .digit
.pad:	cmp cx, 0
	jle .out
	dec di
	mov byte [di], ' '
	dec cx
	jmp .pad
.out:	mov dx, di
	call print
	popad
	ret

picks:	; ax = low word of the BIOS clock
	push es
	push word 40h
	pop es
	mov ax, [es:6Ch]
	pop es
	ret

pi_clock:	; eax = microseconds of the Pi
	mov dx, 404h
	in eax, dx
	ret

measure:
	mov dword [count], 0
	call picks
	mov bx, ax
.edge:	call picks
	cmp ax, bx
	je .edge
	mov [begin], ax
	call pi_clock
	mov [pi0], eax
.loop:	call [proc]
	inc dword [count]
	call picks
	sub ax, [begin]
	cmp ax, TICKS
	jb .loop
	mov [taken], ax
	call pi_clock
	mov ecx, eax
	mov dword [speed], -1
	cmp eax, -1			; not PiDOS
	je .done
	sub ecx, [pi0]
	jz .done
	movzx eax, word [taken]
	mov edx, 5492540		; us per tick * 100
	mul edx
	mov ebx, ecx
	shr ebx, 1
	add eax, ebx
	adc edx, 0
	div ecx
	mov [speed], eax
.done:	ret

; ---------------- the tests, each call is one round ----------------

t_int:	mov cx, 2000
	mov eax, 12345678h
	mov ebx, 9ABCDEFh
	xor edx, edx
.l:	add eax, ebx
	rol ebx, 3
	xor edx, eax
	lea ebx, [ebx+edx*4+7]
	shr eax, 1
	test edx, 1
	jz .s
	sub eax, edx
.s:	dec cx
	jnz .l
	ret

t_mul:	mov cx, 500
	mov ebx, 1234567
.l:	mov eax, ebx
	mov edx, 98765
	mul edx
	mov esi, 1000003
	and edx, 0FFFFh
	div esi
	add ebx, edx
	dec cx
	jnz .l
	ret

t_mem:	push es
	push ds
	mov ax, cs
	add ax, 1000h
	mov ds, ax
	add ax, 800h
	mov es, ax
	xor si, si
	xor di, di
	cld
	mov cx, 8192
	rep movsd
	pop ds
	pop es
	ret

t_fpu:	mov cx, 500
	fld dword [f1]
	fld dword [f2]
.l:	fld st0
	fmul st0, st2
	fadd dword [f3]
	fdiv dword [f4]
	fstp st1
	dec cx
	jnz .l
	fstp st0
	fstp st0
	ret

t_vga:	push es
	mov ax, 0B800h			; text memory, page 4 and up: not to be seen
	mov es, ax
	mov di, 4000h
	mov eax, 07200720h
	cld
	mov cx, 4096
	rep stosd
	pop es
	ret

tests:	dw n1, t_int
	dd 1013
	dw n2, t_mul
	dd 1531
	dw n3, t_mem
	dd 2649
	dw n4, t_fpu
	dd 1219
	dw n5, t_vga
	dd 798
	dw 0

hello:	db 13, 10, ' PDBENCH 1 - PiDOS Benchmark        486DX2-66 = 100', 13, 10, 13, 10
	db ' Test                   Punkte    Pi-Tempo', 13, 10
	db ' ------------------------------------------', 13, 10, '$'
n1:	db ' Rechnen (Ganzzahl)    $'
n2:	db ' Malnehmen und Teilen  $'
n3:	db ' Speicher kopieren     $'
n4:	db ' Kommazahlen (FPU)     $'
n5:	db ' Grafikspeicher        $'
sumtext	db ' ------------------------------------------', 13, 10, ' Durchschnitt          $'
gap:	db '    $'
percent: db ' %$'
crlf:	db 13, 10, '$'
bye:	db 13, 10, 13, 10, ' Pi-Tempo unter 100 %: Der Pi ist zu langsam fuer diesen PC.', 13, 10
	db ' Dann im Menue (Strg+Esc) eine kleinere CPU waehlen.', 13, 10, '$'
	align 4
f1:	dd 1.000123
f2:	dd 3.14159
f3:	dd 0.5
f4:	dd 1.25
raw:	db 0
	align 4
total:	dd 0
number:	dd 0
worst:	dd 0x7fffffff
count:	dd 0
speed:	dd 0
pi0:	dd 0
proc:	dw 0
begin:	dw 0
taken:	dw 0
buffer:	times 16 db 0
