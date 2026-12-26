; The first sector of a hard disk image made in the menu: starts the active
; partition. If nothing there can be started, the BIOS goes on with the next disk.
; nasm -f bin; its bytes are in core/image.c
	org 0x600
	cli
	xor ax, ax
	mov ss, ax
	mov sp, 0x7c00
	mov ds, ax
	mov es, ax
	sti
	cld
	mov si, 0x7c00
	mov di, 0x600
	mov cx, 256
	rep movsw
	jmp 0:go
go:	mov si, 0x600 + 446
	mov cx, 4
look:	test byte [si], 0x80
	jnz found
	add si, 16
	loop look
next:	int 0x18
	jmp $
found:	mov bp, 3
again:	mov dl, 0x80
	mov dh, [si + 1]
	mov cx, [si + 2]
	mov bx, 0x7c00
	mov ax, 0x0201
	int 0x13
	jnc ok
	xor ax, ax
	int 0x13
	dec bp
	jnz again
	jmp next
ok:	cmp word [0x7dfe], 0xaa55
	jne next
	jmp 0:0x7c00
