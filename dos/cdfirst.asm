; cdfirst.asm -- D: for the CD drive, the hard disks D: and up move on by one letter.
;
; DOS gives the letters to the hard disks first, the CD driver (SHSUCDX, MSCDEX) takes
; the first one that is free. This program makes D: the free one; it has to run before the
; CD driver, in FDAUTO.BAT or AUTOEXEC.BAT. Without /Y it asks PiDOS whether it is wanted
; (menu: Floppies, CD - "CD is always D:", ports 5044h and 5045h); if not, or on
; another PC, it does nothing. Any DOS from 3.1 on.
;   nasm -f bin -o CDFIRST.COM cdfirst.asm
        org     100h
        cpu     8086

        mov     si, 81h                 ; /Y: do it without asking PiDOS
next:   lodsb
        cmp     al, 13
        je      ask
        cmp     al, '/'
        jne     next
        lodsb
        and     al, 0DFh
        cmp     al, 'Y'
        je      go
        cmp     al, 13
        jne     next
ask:    mov     dx, 5044h
        in      al, dx
        cmp     al, 'P'
        jne     quiet
        inc     dx
        in      al, dx
        cmp     al, 0A1h
        jne     quiet

go:     mov     ah, 30h
        int     21h
        cmp     al, 3
        jb      quiet
        mov     bp, 51h                 ; bytes per drive
        je      size
        mov     bp, 58h
size:   mov     ah, 52h
        int     21h
        mov     cl, [es:bx+21h]         ; LASTDRIVE
        xor     ch, ch
        les     di, [es:bx+16h]         ; the table of the drives
        mov     ax, bp
        add     ax, ax
        add     ax, bp
        add     di, ax                  ; D:
        mov     [first], di
        mov     bx, 3
look:   cmp     bx, cx
        jae     full
        mov     ax, [es:di+43h]
        test    ax, ax
        jz      free
        cmp     ax, 4000h               ; a plain disk, no CD, network, SUBST
        jne     other
        add     di, bp
        inc     bx
        jmp     look

free:   cmp     bx, 3
        je      quiet                   ; D: is free as it is
        mov     [last], bl
        mov     ah, 0Dh                 ; write out what DOS still keeps
        int     21h
        push    es
        pop     ds
        cli
        cld
up:     mov     si, di                  ; the disk before it moves here
        sub     si, bp
        push    si
        push    di
        mov     cx, bp
        rep     movsb
        pop     di
        mov     al, bl
        add     al, 'A'
        mov     [di], al                ; its path starts with the letter
        push    ds
        lds     si, [di+45h]            ; its parameter block: the number of the drive,
        mov     [si], bl                ; and DOS has to look at the disk afresh
        cmp     bp, 58h
        jb      old
        inc     si
old:    mov     byte [si+17h], 0FFh     ; DOS 3: 17h, later ones: 18h
        pop     ds
        pop     di
        dec     bx
        cmp     bx, 3
        ja      up
        mov     word [di+43h], 0        ; D: is free now
        mov     byte [di], 'D'
        mov     byte [di+3], 0
        sti
        push    cs
        pop     ds
        add     byte [last], 'A'
        mov     al, [last]
        mov     [upto], al
        cmp     al, 'E'
        je      one
        mov     dx, many
        jmp     say
one:    mov     dx, done
say:    mov     ah, 9
        int     21h
quiet:  mov     ax, 4C00h
        int     21h

full:   mov     dx, nofree
        jmp     fail
other:  mov     dx, late
fail:   mov     ah, 9
        int     21h
        mov     ax, 4C01h
        int     21h

done:   db      'D: is for the CD drive, the hard disk D: is E: now.', 13, 10, '$'
many:   db      'D: is for the CD drive, the hard disks from D: on are E: to '
upto:   db      'E: now.', 13, 10, '$'
nofree: db      'CDFIRST: no free letter, please raise LASTDRIVE.', 13, 10, '$'
late:   db      'CDFIRST: has to run before the CD driver.', 13, 10, '$'
first:  dw      0
last:   db      0
