#!/usr/bin/env python3
"""machine.py [OUT]: machine.reg, the PC this installation is made for, as Windows' hardware detection enters it below HKLM\\Enum.

The PC is the installer's own choice, not a reading of anybody's computer: a plain ISA PC/AT with the standard parts at
their standard addresses, the same PC Neo98's setup has always installed on (the hardware Neo98 itself shows, display,
sound, network card and CD-ROM, replaces these entries afterwards: tools/hardware_setup.py). Each row is what
SYSDETMG.DLL's detection function of that name (MSDET.INF) writes for the part: the INF and the name, its resources as
the boot configuration, and the key detection verifies the part with later. The resource choices (LogConfig) are not
here: SETUPX.DLL's device installer writes them from the INF.
`python3 tools/machine.py test REFERENCE.reg` compares the result with a table read from an installation (the test only)."""
import re, struct, sys
from pathlib import Path
io = lambda first, last, decode=0xff: (2, struct.pack('<HHHHHBB', 0, 12, first, last, 0, 0, decode))   # decode: 3 = 10 bits, FFh = 16
irq = lambda number, flags=0: (4, struct.pack('<HHHH', flags, number, 0, 0))                          # flags 1: the line can be shared
dma = lambda channel: (3, bytes([0, channel, 0, 0]))
mem = lambda first, last: (1, struct.pack('<HHIII', 0, 20, first, last, 0))
BIOS_DATE = '06/23/99'
# (devnode, INF, name, detection function, no question in Setup, detection flags, verify key, boot resources, its own values, later values)
DETECTED = [
    ('Root\\*PNP0C00\\0000', 'MACHINE.INF', 'Plug and Play BIOS', 'DETECTBUS', 1, 0x40, '50,50,42,00',
     [], [('PnPBIOSVer', 'hex:10'), ('PnPStrucOffset', 'hex:c0,60')], []),
    ('Root\\*PNP0000\\0000', 'MACHINE.INF', 'Programmable interrupt controller', 'DETECTPIC', 1, 0, '20,00,00,00',
     [io(0x20, 0x21), io(0xa0, 0xa1), irq(2)], [], []),
    ('Root\\*PNP0200\\0000', 'MACHINE.INF', 'Direct memory access controller', 'DETECTDMA', 1, 0, '00,00,00,00',
     [io(0x0, 0xf), io(0x81, 0x83), io(0x87, 0x87), io(0x89, 0x8b), io(0x8f, 0x8f), io(0xc0, 0xdf), dma(4)], [], []),
    ('Root\\*PNP0B00\\0000', 'MACHINE.INF', 'System CMOS/real time clock', 'DETECTCMOS', 1, 0, '70,00,00,00',
     [io(0x70, 0x71), irq(8)], [], []),
    ('Root\\*PNP0100\\0000', 'MACHINE.INF', 'System timer', 'DETECTTIMER', 1, 0, '40,00,00,00',
     [io(0x40, 0x43), irq(0)], [], []),
    ('Root\\*PNP0800\\0000', 'MACHINE.INF', 'System speaker', 'DETECTSPEAKER', 1, 0, '61,00,00,00',
     [io(0x61, 0x61)], [], []),
    ('Root\\*PNP0C04\\0000', 'MACHINE.INF', 'Numeric data processor', 'DETECTNDP', 1, 0, 'f0,00,00,00',
     [io(0xf0, 0xff), irq(13)], [], []),
    # 64 MB: 640 KB of conventional memory, the rest less the first megabyte and 256 KB as extended memory.
    ('Root\\*PNP0C01\\0000', 'MACHINE.INF', 'System board', 'DETECTSYSTEM', 1, 0, '53,59,53,42',
     [], [('CPU', '"Pentium Pro"'), ('ConvMem', 'hex:00,00,0a,00'), ('ExtMem', 'hex:00,fc,ff,03'), ('MachineType', '"IBM PC/AT"'),
          ('Model', 'hex:fc'), ('Submodel', 'hex:00'), ('Revision', 'hex:01'), ('BIOSVersion', '""'), ('BIOSDate', f'"{BIOS_DATE}"'), ('BusType', '"ISA"')], []),
    ('Root\\*PNP0303\\0000', 'KEYBOARD.INF', 'Standard 101/102-Key or Microsoft Natural Keyboard', 'DETECTKBD', 0, 0, '60,00,01,00',
     [io(0x60, 0x60), io(0x64, 0x64), irq(1)], [('KeyboardID', 'hex:ab,41')], []),
    ('Root\\*PNP0C05\\0000', 'MACHINE.INF', 'Advanced Power Management support', 'DETECTAPMBIOS', 1, 0, '41,50,4d,42',
     [], [('APMBiosVer', 'hex:02,01'), ('APMFlags', 'hex:03,00'), ('APMMenuSuspend', 'hex:01')], []),
    ('Root\\*PNP0F0E\\0000', 'MSMOUSE.INF', 'Standard PS/2 Port Mouse', 'DETECTPS2MOUSE', 0, 0, '00,00,04,00',
     [irq(12)], [], []),
    ('Root\\*PNP0700\\0000', 'MSFDC.INF', 'Standard Floppy Disk Controller', 'DETECTFLOPPY', 1, 0, 'f2,03,00,00',
     [io(0x3f2, 0x3f5, 3), irq(6), dma(2)], [], []),
    ('Root\\*PNP0600\\0000', 'MSHDC.INF', 'Standard IDE/ESDI Hard Disk Controller', 'DETECTESDI', 1, 0, 'f0,01,00,06',
     [io(0x1f0, 0x1f7, 3), io(0x3f6, 0x3f6, 3), irq(14)], [], []),
    ('Root\\*PNP0600\\0001', 'MSHDC.INF', 'Standard IDE/ESDI Hard Disk Controller', 'DETECTESDI', 1, 0, '70,01,00,06',
     [io(0x170, 0x177, 3), io(0x376, 0x376, 3), irq(15)], [], []),
    # The network card before its installation: Setup's network page enters it by its ID, with the mark "to be installed".
    ('Root\\Net\\0000', None, None, None, 0, 0, None, [], [('Class', '"Net"'), ('HardwareID', '"*PNP8387"'), ('ConfigFlags', 'hex:20,00,00,00')], []),
    # The display adapter of that PC; the driver does not start on Neo98's adapter, which Windows notes as the reason.
    ('Root\\*PNP0905\\0000', 'dxcirrus.inf', 'Cirrus Logic', 'DETECTCIRRUSDESKTOP', 0, 0, 'ff,ff,ff,ff,00,00,00,00,00,00',
     [io(0x3b0, 0x3bb, 3), io(0x3c0, 0x3df, 3), mem(0xa0000, 0xaffff), mem(0xb8000, 0xbffff)], [],
     [('FailReasonString', '"Cant start theVGA, after init complete."'), ('FailReason', 'hex(4):0b,00,00,00'), ('FailReasonID', 'hex(4):0b,01,00,00')]),
    ('Root\\*PNP0500\\0000', 'MSPORTS.INF', 'Communications Port (COM1)', 'DETECTCOM', 1, 0, 'f8,03,00,00',
     [io(0x3f8, 0x3ff, 3), irq(4, 1)], [('PortName', '"COM1"')], [('FRIENDLYNAME', '"Communications Port (COM1)"')]),
    ('Root\\*PNP0400\\0000', 'MSPORTS.INF', 'Printer Port (LPT1)', 'DETECTLPT', 1, 0, '78,03,50,4c',
     [io(0x378, 0x37a, 3)], [('PortName', '"LPT1"')], [('FRIENDLYNAME', '"Printer Port (LPT1)"')]),
]
# The drives the disk drivers report on those controllers: (bus, controller and its port, manufacturer, product, revision,
# SCSI device type, class ID, drive letter, the driver's other values in its order).
DRIVES = [
    ('FLOP', 'ROOT&*PNP0700&000000', 'GENERIC ', 'NEC  FLOPPY DISK', '    ', 0x0a, 'GenDisk', 'A', [], [('Int13', 'hex:01'), ('Removable', 'hex:01')], []),
    ('ESDI', 'ROOT&*PNP0600&000000', 'GENERIC ', 'IDE  DISK TYPE95', '    ', 0x00, 'GenDisk', 'C', [], [('Int13', 'hex:01')], [('IDEMaster', 'hex:01')]),
    ('SCSI', 'ROOT&*PNP0600&000100', 'QEMU    ', 'QEMU DVD-ROM    ', '2.5+', 0x05, 'GenCD', 'D',
     [('AutoInsertNotification', 'hex:01'), ('SCSITargetID', '"0"'), ('SCSILUN', '"0"')], [('Removable', 'hex:01')], [('IDEMaster', 'hex:01')]),
]
CAPABILITIES = ('Capabilities', 'hex:14,00,00,00')
def boot(resources):
    """A boot configuration of Config Manager: the header, the priority 0, each resource with its size and type, a size of 0."""
    data = bytes.fromhex('0a040000') + struct.pack('<I', 0) + b''.join(struct.pack('<II', len(r) + 8, kind) + r for kind, r in resources) + struct.pack('<I', 0)
    return 'hex:' + ','.join(f'{b:02x}' for b in data)
def keys():
    for node, inf, name, function, quiet, flags, verify, resources, own, later in DETECTED:
        values = []
        if inf:
            values += [('InfName', f'"{inf}"'), ('DeviceDesc', f'"{name}"'), ('HardwareID', '"%s"' % node.split('\\')[1]), ('DetFunc', f'"*:{function}"')]
            values += [('NoSetupUI', '"1"')] * quiet + [('DetFlags', 'hex:%02x,00,00,00' % flags)]
            values += [('BootConfig', boot(resources))] * bool(resources) + [('VerifyKey', 'hex:' + verify)]
        yield node, values + own + [CAPABILITIES] + later
    for bus, port, maker, product, revision, kind, generic, letter, first, middle, last in DRIVES:
        ident = re.sub(r'[ ,\\]', '_', maker + product + revision[:1])
        yield f'{bus}\\{ident}\\{port}', [CAPABILITIES] + first + [('RevisionLevel', f'"{revision}"'), ('ProductId', f'"{product}"'), ('Manufacturer', f'"{maker}"'),
            ('DeviceType', 'hex:%02x' % kind)] + middle + [('CurrentDriveLetterAssignment', f'"{letter}"')] + last + [
            ('HardwareID', f'"{ident},{generic},{bus}\\\\{ident}"'), ('DeviceDesc', f'"{maker.strip()} {product}"')]
def text():
    return 'REGEDIT4\r\n' + ''.join('\r\n[HKEY_LOCAL_MACHINE\\Enum\\%s]\r\n' % key + ''.join(f'"{n}"={v}\r\n' for n, v in values) for key, values in keys())
def read(path):
    """The keys of a .reg file with their values in order, without the resource choices."""
    out = []
    for block in re.split(r'\n(?=\[)', Path(path).read_bytes().decode('latin-1').replace('\\\r\n  ', '').replace('\r', ''))[1:]:
        lines = [l for l in block.split('\n') if l]
        if not lines[0].lower().endswith('\\logconfig]'): out.append((lines[0][25:-1], [(l.split('"')[1], l.split('=', 1)[1]) for l in lines[1:]]))
    return out
if __name__ == '__main__':
    if sys.argv[1:2] == ['test']:
        mine, theirs = [(k, v) for k, v in keys()], read(sys.argv[2])
        for (k, v), (k2, v2) in zip(mine, theirs): assert (k, v) == (k2, v2), (k, [x for x in zip(v, v2) if x[0] != x[1]])
        assert len(mine) == len(theirs); print(f'{len(mine)} devices as in {sys.argv[2]}')
    else: Path(sys.argv[1] if sys.argv[1:] else Path(__file__).parent.parent / 'machine.reg').write_bytes(text().encode('latin-1'))
