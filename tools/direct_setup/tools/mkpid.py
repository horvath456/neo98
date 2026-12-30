#!/usr/bin/env python3
"""mkpid.py OUT.EXE [FLAGS1 [FLAGS2]]: a 16-bit Windows program that asks Windows 98's own code whether a product key is valid.

It reads key= from [k] of C:\\NEOPID.INI, calls SETUPX.DLL's export PIDGEN3 (ordinal 825; it loads PIDGEN.DLL and
calls PIDGen), and writes result= (PIDGEN3's return value as a digit; 0 is a valid key), pid= (the product ID) and
an empty key= back, and the digital product ID (100h bytes) into C:\\NEOPID.BIN. The key is in no argument and no log; the caller deletes the INI.
PIDGEN3(lpKey, flags1, flags2, lpOemId, word, lpProductId, lpDigitalPid, lpWord), read from SETUPX.DLL 6:5936h."""
import struct, subprocess, sys, tempfile, os
ITEMS = [('sec', b'k\0'), ('kkey', b'key\0'), ('kres', b'result\0'), ('kpid', b'pid\0'), ('empty', b'\0'),
         ('file', b'C:\\NEOPID.INI\0'), ('bin', b'C:\\NEOPID.BIN\0'), ('res', b'9\0'), ('hinst', b'\0\0'), ('outw', b'\0\0'),
         ('keybuf', bytes(64)), ('pid2', bytes(64)), ('dpid', bytes(0x110))]
CODE = '''bits 16
cpu 386
%macro api 0
    call 0x0000:0xffff
%endmacro
start:
    api                 ; KERNEL.91 InitTask
    or ax, ax
    jz done
    mov [hinst], di
    push word 0
    api                 ; KERNEL.30 WaitEvent
    push word [hinst]
    api                 ; USER.5 InitApp
    push ds
    push word sec
    push ds
    push word kkey
    push ds
    push word empty
    push ds
    push word keybuf
    push word 63
    push ds
    push word file
    api                 ; KERNEL.128 GetPrivateProfileString
    push ds
    push word keybuf
    push word FLAGS1
    push word FLAGS2
    push word 0
    push word 0
    push word 0
    push ds
    push word pid2
    push ds
    push word dpid
    push ds
    push word outw
    api                 ; SETUPX.825 PIDGEN3
    add al, '0'
    mov [res], al
    push ds
    push word sec
    push ds
    push word kkey
    push ds
    push word empty
    push ds
    push word file
    api                 ; KERNEL.129 WritePrivateProfileString: the key goes
    push ds
    push word sec
    push ds
    push word kres
    push ds
    push word res
    push ds
    push word file
    api                 ; KERNEL.129
    push ds
    push word sec
    push ds
    push word kpid
    push ds
    push word pid2
    push ds
    push word file
    api                 ; KERNEL.129
    push ds
    push word bin
    push word 0
    api                 ; KERNEL.83 _lcreat
    mov si, ax
    push si
    push ds
    push word dpid
    push word 0x100
    api                 ; KERNEL.86 _lwrite: the digital product ID
    push si
    api                 ; KERNEL.81 _lclose
done:
    mov ax, 0x4c00
    int 0x21
'''
CALLS = [(1, 91), (1, 30), (2, 5), (1, 128), (3, 825), (1, 129), (1, 129), (1, 129), (1, 83), (1, 86), (1, 81)]   # (module, ordinal) in order
def make(code_text, items, calls, defines=()):
    """A 16-bit Windows program: CODE in nasm syntax with `api` for each far call, the data items, and for
    each `api` in order its (module, ordinal) of KERNEL (1), USER (2), SETUPX (3)."""
    data = bytearray(16); where = {}          # the first 16 bytes belong to KERNEL (the instance data of a task)
    for name, value in items: where[name] = len(data); data += value
    with tempfile.TemporaryDirectory() as t:
        open(t + '/c.asm', 'w').write(code_text)
        subprocess.run(['nasm', '-f', 'bin', *[f'-D{k}={v}' for k, v in where.items()], *defines, '-o', t + '/c.bin', t + '/c.asm'], check=True)
        code = open(t + '/c.bin', 'rb').read()
    spots = []; at = 0
    while (at := code.find(b'\x9a\xff\xff\x00\x00', at)) >= 0: spots.append(at + 1); at += 5
    assert len(spots) == len(calls), (len(spots), len(calls))
    relocs = struct.pack('<H', len(calls)) + b''.join(struct.pack('<BBHHH', 3, 1, s, m, o) for s, (m, o) in zip(spots, calls))
    stub = bytearray(0x40); stub[0:2] = b'MZ'; struct.pack_into('<H', stub, 0x18, 0x40); struct.pack_into('<I', stub, 0x3c, 0x40)
    segtab = 0x40; resident = segtab + 16; name = b'\x06NEOPID\0\0' + b'\0'
    modref = resident + len(name); imported = modref + 6
    names = b'\0' + b'\x06KERNEL' + b'\x04USER' + b'\x06SETUPX'
    entry = imported + len(names); entries = b'\0\0'
    nonres = 0x40 + entry + len(entries); nonresident = b'\x06NEOPID\0\0\0'
    first = (nonres + len(nonresident) + 15) // 16 * 16; second = (first + len(code) + len(relocs) + 15) // 16 * 16
    header = struct.pack('<2sBBHHIHHHHHHHHHHHHHHHHIHHHBBHHHH', b'NE', 5, 0, entry, len(entries), 0, 0x0302, 2, 0x400, 0xc000,
                         0, 1, 0, 2, 2, 3, len(nonresident), segtab, resident, resident, modref, imported, nonres, 0, 4, 0, 2, 0, 0, 0, 0, 0x030a)
    assert len(header) == 0x40
    segments = struct.pack('<HHHH', first // 16, len(code), 0x0150, len(code)) + struct.pack('<HHHH', second // 16, len(data), 0x0051, len(data))
    out = bytes(stub) + header + segments + name + struct.pack('<HHH', 1, 8, 13) + names + entries + nonresident
    out = out.ljust(first, b'\0') + code + relocs
    return out.ljust(second, b'\0') + bytes(data)
def build(flags1=0, flags2=0):
    return make(CODE, ITEMS, CALLS, [f'-DFLAGS1={flags1}', f'-DFLAGS2={flags2}'])
START = '''bits 16
cpu 386
%macro api 0
    call 0x0000:0xffff
%endmacro
start:
    api                 ; KERNEL.91 InitTask
    or ax, ax
    jz done
    mov [hinst], di
    push word 0
    api                 ; KERNEL.30 WaitEvent
    push word [hinst]
    api                 ; USER.5 InitApp
'''
def classes(infs, flags=0x00800000):
    """A program that calls SETUPX.DLL's DiInstallClass (ordinal 321; lpInf, dwFlags, read at 5:3F2Ch) for each
    INF path: the class key below Services\\Class from the INF's [ClassInstall], as Setup makes it.
    Each result goes into [c] of C:\\NEOCLASS.INI under the number of the INF, as a letter from A (0, done)."""
    items = [('hinst', b'\0\0'), ('sec', b'c\0'), ('file', b'C:\\NEOCLASS.INI\0'), ('res', b'A\0')]
    code = START; calls = [(1, 91), (1, 30), (2, 5)]
    for i, inf in enumerate(infs):
        items += [(f's{i}', inf.encode('ascii') + b'\0'), (f'n{i}', str(i).encode() + b'\0')]
        code += f'''    push ds
    push word s{i}
    push dword {flags}
    api                 ; SETUPX.321 DiInstallClass
    and al, 15
    add al, 'A'
    mov [res], al
    push ds
    push word sec
    push ds
    push word n{i}
    push ds
    push word res
    push ds
    push word file
    api                 ; KERNEL.129 WritePrivateProfileString
'''
        calls += [(3, 321), (1, 129)]
    return make(code + 'done:\n    mov ax, 0x4c00\n    int 0x21\n', items, calls)
if __name__ == '__main__':
    open(sys.argv[1], 'wb').write(build(*(int(x, 0) for x in sys.argv[2:4])))
def sections(commands):
    """A program that calls SETUPX.DLL's InstallHinfSection (ordinal 527, as RUNDLL does) for each command line
    "SECTION 128 C:\\NEOINF\\NAME.INF" in turn: every section in one process, without a start of Windows for each.
    last= in [s] of C:\\NEOSEC.INI is the number of the section that was reached."""
    items = [('hinst', b'\0\0'), ('sec', b's\0'), ('klast', b'last\0'), ('file', b'C:\\NEOSEC.INI\0')]
    code = START; calls = [(1, 91), (1, 30), (2, 5)]
    for i, command in enumerate(commands):
        items += [(f'c{i}', command.encode('ascii') + b'\0'), (f'n{i}', str(i).encode() + b'\0')]
        code += f'''    push ds
    push word sec
    push ds
    push word klast
    push ds
    push word n{i}
    push ds
    push word file
    api                 ; KERNEL.129 WritePrivateProfileString
    push word 0
    push word [hinst]
    push ds
    push word c{i}
    push word 1
    api                 ; SETUPX.527 InstallHinfSection
'''
        calls += [(1, 129), (3, 527)]
    return make(code + 'done:\n    mov ax, 0x4c00\n    int 0x21\n', items, calls)
def devices(ids):
    """A program that installs each device (a devnode ID such as Root\\*PNP0C01\\0000, whose key below HKLM\\Enum holds
    the HardwareID) as Windows does for a new devnode: CM_Locate_DevNode (CONFIGMG's 16-bit entry, INT 2Fh AX=1684h
    BX=33h, service 2), SETUPX.DLL's DiCreateDeviceInfo (303), DiBuildCompatDrvList (300), the best driver of that
    list selected (DEVICE_INFO: lpCompatDrvList at 234h, lpSelectedDriver at 23Ch), DiCallClassInstaller (308)
    with DIF_INSTALLDEVICE (2). The list is not destroyed: the program ends.
    r= in [d] of C:\\NEODEV.INI has three letters for each device, AAA = devnode found, driver found, installed;
    a small letter in the middle is DiCreateDeviceInfo's error, N no driver in any INF."""
    items = [('hinst', b'\0\0'), ('sec', b'd\0'), ('key', b'r\0'), ('file', b'C:\\NEODEV.INI\0'), ('cm', bytes(4)), ('dn', bytes(4)), ('lpdi', bytes(4)), ('hkey', bytes(4)), ('mdid', b'MatchingDeviceId\0'),
             ('res', b'Z' * (3 * len(ids)) + b'\0'), ('flags', (0x50c).to_bytes(4, 'little')), ('netdi', b'NETDI.DLL\0'), ('proc', bytes(4))]
    # The second boot of a real installation: SETUPX's flags are 50Ch there (no "in Setup", no "first time"), in the one
    # copy of SETUPX.DLL every program shares. NETDI installs the network's defaults by them (see the end).
    code = START + '''    push ds
    push word flags
    push word 1
    api                 ; SETUPX.112 suGetSetSetupFlags(&flags, set)
    push ss
    pop ds
'''; calls = [(1, 91), (1, 30), (2, 5), (3, 112)]
    for i, name in enumerate(ids):
        items.append((f's{i}', name.encode('ascii') + b'\0'))
        code += f'''    mov ax, 0x1684
    mov bx, 0x33
    xor di, di
    mov es, di
    int 0x2f            ; asked for each device: the entry of an earlier call is gone after an installation
    mov [cm], di
    mov [cm+2], es
    mov dword [dn], 0
    push dword 0
    push ds
    push word s{i}
    push ds
    push word dn
    mov bp, sp
    sub bp, 4           ; CONFIGMG reads its arguments at BP+4, as from the near C function that calls it
    mov ax, 2
    call far [cm]       ; CM_Locate_DevNode(&dn, id, 0)
    add sp, 12
    push ss
    pop ds              ; SS is this program's data; a class installer may come back with another DS
    and al, 15
    add al, 'A'
    mov [res+{3 * i}], al
    cmp al, 'A'
    jne near w{i}
    push ds
    push word lpdi
    push dword 0
    push dword [dn]
    push dword 0
    push dword 0
    push dword 0
    push word 0
    api                 ; SETUPX.303 DiCreateDeviceInfo
    push ss
    pop ds
    and al, 15
    add al, 'a'
    mov [res+{3 * i + 1}], al
    cmp al, 'a'
    jne near w{i}
    push dword [lpdi]
    api                 ; SETUPX.300 DiBuildCompatDrvList
    push ss
    pop ds
    mov byte [res+{3 * i + 1}], 'N'
    les bx, [lpdi]
    mov eax, [es:bx+0x234]
    mov [es:bx+0x23c], eax
    or eax, eax
    jz w{i}
    mov byte [res+{3 * i + 1}], 'A'
    push word 2
    push dword [lpdi]
    api                 ; SETUPX.308 DiCallClassInstaller(DIF_INSTALLDEVICE)
    push ss
    pop ds
    and al, 15
    add al, 'A'
    mov [res+{3 * i + 2}], al
    push dword [lpdi]   ; MatchingDeviceId in the driver's key, as SYSDM.CPL 4:2034h writes it after an installation:
    push ds             ; the hardware ID of the selected driver node (24h), or its compatible ID (28h)
    push word hkey
    push word 2
    api                 ; SETUPX.319 DiOpenDevRegKey(lpdi, &hkey, DIREG_DRV)
    push ss
    pop ds
    or ax, ax
    jnz w{i}
    les bx, [lpdi]
    les bx, [es:bx+0x23c]
    les bx, [es:bx+0x24]
    cmp byte [es:bx], 0
    jnz h{i}
    les bx, [lpdi]
    les bx, [es:bx+0x23c]
    les bx, [es:bx+0x28]
    cmp byte [es:bx], 0
    jz c{i}
h{i}:
    mov di, bx
    xor cx, cx
l{i}:
    cmp byte [es:di], 0
    je m{i}
    inc di
    inc cx
    jmp l{i}
m{i}:
    push dword [hkey]
    push ds
    push word mdid
    push dword 0
    push dword 1
    push es
    push bx
    push word 0
    push cx
    api                 ; SETUPX.53 SURegSetValueEx
    push ss
    pop ds
c{i}:
    push dword [hkey]
    api                 ; SETUPX.39 SURegCloseKey
    push ss
    pop ds
w{i}:
    push ds
    push word sec
    push ds
    push word key
    push ds
    push word res
    push ds
    push word file
    api                 ; KERNEL.129 WritePrivateProfileString
'''
        calls += [(3, 303), (3, 300), (3, 308), (3, 319), (3, 53), (3, 39), (1, 129)]
    # Windows tells the network installer when every device is there (NETDI.DLL's EnumComplete, ordinal 84, no arguments):
    # with "batch install" pending in NetSetupFlags it brings the defaults of a PC with an adapter, TCP/IP and a logon client.
    code += '''    push ds
    push word netdi
    api                 ; KERNEL.95 LoadLibrary
    cmp ax, 32
    jb done
    push ax
    push dword 84
    api                 ; KERNEL.50 GetProcAddress
    mov [proc], ax
    mov [proc+2], dx
    or ax, dx
    jz done
    call far [proc]     ; EnumComplete()
    push ss
    pop ds
'''; calls += [(1, 95), (1, 50)]
    return make(code + 'done:\n    mov ax, 0x4c00\n    int 0x21\n', items, calls)
def export(ordinal):
    """A program that calls one export of SETUPX that takes no arguments, with SETUPX's flags of the second boot (50Ch, see
    job): OpkRemoveInstalledNetDevice is 623."""
    code = START + '''    push ds
    push word flags
    push word 1
    api                 ; SETUPX.112 suGetSetSetupFlags(&flags, set)
    push ss
    pop ds
    api                 ; the export
done:
    mov ax, 0x4c00
    int 0x21
'''
    return make(code, [('hinst', b'\0\0'), ('flags', (0x50c).to_bytes(4, 'little'))], [(1, 91), (1, 30), (2, 5), (3, 112), (3, ordinal)])
def job(library, name, command=''):
    """RUNDLL for one job of the first boot, "rundll.exe LIBRARY,NAME", with SETUPX's flags of the second boot (50Ch).
    Windows has one copy of SETUPX.DLL for every program, and MSGSRV32 sets the flags in it (DoFirstRunScreens) before the
    jobs run; NETDI's part of a job goes by them.
    shortcut: Neo98 gives each program its own copy of a 16-bit DLL, so a job that needs the flags runs through this
    program; drop it when Neo98 shares them."""
    items = [('hinst', b'\0\0'), ('flags', (0x50c).to_bytes(4, 'little')), ('lib', library.encode('ascii') + b'\0'), ('name', name.upper().encode('ascii') + b'\0'),
             ('proc', bytes(4)), ('empty', command.encode('ascii') + b'\0')]
    code = START + '''    push ds
    push word flags
    push word 1
    api                 ; SETUPX.112 suGetSetSetupFlags(&flags, set)
    push ss
    pop ds
    push ds
    push word lib
    api                 ; KERNEL.95 LoadLibrary
    cmp ax, 32
    jb done
    push ax
    push ds
    push word name
    api                 ; KERNEL.50 GetProcAddress
    mov [proc], ax
    mov [proc+2], dx
    or ax, dx
    jz done
    mov bp, sp          ; an export without arguments leaves RUNDLL's four on the stack
    push word 0
    push word [hinst]
    push ds
    push word empty
    push word 1
    call far [proc]     ; (hwnd, hinst, lpszCmdLine, nCmdShow)
    push ss
    pop ds
    mov sp, bp
done:
    mov ax, 0x4c00
    int 0x21
'''
    return make(code, items, [(1, 91), (1, 30), (2, 5), (3, 112), (1, 95), (1, 50)])
