# The internet in a DOS program

A DOS program of the 90s went online in one of two ways: a modem on a COM
port that dialed a number, or a network card with a packet driver and a
TCP/IP stack in the program itself (mTCP, Watt-32, Arachne, the stack of a
game). Windows 98 gave a DOS box neither: its own dial-up and TCP/IP were
for Windows programs. Neo98 gives a DOS program both, through the
**Network** page of the program's properties (right click, Properties, or
the Properties button of the DOS window's toolbar):

- **Modem on:** None, COM1 to COM4.
- **Packet driver:** None, INT 60h to 63h or 7Eh.

The page writes `neo98_modem=com1` and `neo98_packet_driver=0x60` into the
PIF's MACHINE OPTIONS section (`src/x86_pif_options.cpp`); the machine
started from the PIF has them (`tools/host_dos_vm.cpp`). Both are off
unless the page sets them. As in Windows 98, the properties are those of the
file that is started. A program started by a batch file (Arachne by
`ARACHNE.BAT`) runs in the machine of the batch file, so the page belongs
to the batch file's properties.

### Optional loopback gateway (macOS app)

Quit the app completely. Add `net.gateway_port = PORT` to `settings.ini`,
using one decimal port from 1 to 65535, then relaunch. The Network menu
shows the endpoint. Windows TCP clients can reach only `127.0.0.1` on
that port. Configure the client separately: the host does not provide a
proxy, redirect traffic or fall back to direct connections.

This mode disables host DNS lookups for guest sockets, UDP traffic, ICMP,
listeners, Wi-Fi controls, serial forwarding and both DOS providers above,
even when enabled in a PIF. Game machines inherit the app restriction. A
conflicting game port, duplicate entry or invalid port value stops startup.
Remove the entry and relaunch to return to ordinary network controls.

This is a guest socket policy, not a sandbox for the host process or its
other services. A loopback port does not authenticate a service: another
process could bind it after the gateway exits. Use independent isolation
for untrusted guests. Other hosts and older versions may ignore this setting.

## The modem

A Hayes modem on the chosen COM port (`tools/host_modem.h`, the line of the
port's 16550 in `tools/dosbox_pure_serial.inc`), the kind of the WiFi
modems with Zimodem that DOS machines go online with today. The number it
dials is a host and a port:

| Command | Does |
| --- | --- |
| `ATDT bbs.example.org:23`, `ATD"host:port"` | connects to the port of the host (23 without one) |
| `ATDT192168001010` | twelve digits: the address 192.168.1.10, port 23 |
| `+++` (a second of quiet before and after) | back to command mode, the call stays |
| `ATO` | back to the call |
| `ATH`, DTR dropped (`&D2`) | hangs up |
| `ATZ`, `AT&F`, `ATE`, `ATV`, `ATQ`, `ATX`, `ATS`, `AT&C`, `AT&D`, `ATI` | as on a modem of the time |

Answers: `OK`, `CONNECT 38400` (the rate the program set; `CONNECT` alone
with `X0`), `NO CARRIER` when the other side hangs up, `BUSY` when nobody
listens on the port, `NO ANSWER` when nothing answers or the name is
unknown, `ERROR`; digits with `ATV0`. CTS and DSR are on, DCD while a call
stands (always with `&C0`). The bytes go across as they are, without telnet
translation (Zimodem's `ATS62=0`), and calls do not come in (`ATA`
answers `NO CARRIER`). A dial-up program that speaks PPP or SLIP to a
provider has nobody to speak it with: the modem connects to a host and a
port, nothing else.

## The packet driver

A driver of FTP Software's Packet Driver Specification 1.11 at the chosen
interrupt (`tools/dosbox_pure_packet.inc`): "PKT DRVR" three bytes into its
handler, class 1 (Ethernet), the basic functions (`driver_info`,
`access_type`, `release_type`, `send_pkt`, `terminate`, `get_address`,
`reset_interface`). A frame that arrives raises IRQ 11 as a card does, and
the driver calls the program's receiver twice, for a buffer and with the
frame; under the DPMI host the interrupt goes to real mode like any other,
so a program in protected mode (DJGPP, Watt-32) with a receiver in real
mode gets its frames as well. A program that ends gives its handles back.

Behind the driver is no card but a router of the host
(`tools/host_ethernet.h`), as in a virtual machine behind NAT:

| Address | Is |
| --- | --- |
| 10.0.2.15 | the DOS machine, given by DHCP or BOOTP |
| 10.0.2.2 | the router; a connection to it reaches the computer Neo98 runs on |
| 10.0.2.3 | the name server (the host's own resolver, A records) |
| 255.255.255.0 | the mask |

Every other address is the internet. The router answers ARP for every
address but the machine's own, so a program set up by hand works with any
address and any gateway, and with any name server of 10.0.2.x or a real one
of the internet. TCP and UDP go out through sockets of the host; ICMP echo
is answered by the router for its own addresses and goes out where the host
allows a ping socket (macOS does; Linux where `net.ipv4.ping_group_range`
lets the user). Connections do not come in, and there is no IPv6.

## Programs

- **holler** (`net=packet` or `net=modem`, `com=1`): both ways reach its
  server.
- **mTCP**: a file with `PACKETINT 0x60`, `SET MTCPCFG=` naming it, `DHCP`,
  then `HTGET`, `FTP`, `IRCJR`, `TELNET`.
- **Arachne**: the packet driver on the properties of `ARACHNE.BAT`, and
  "BOOTP or DHCP" in its Packet Wizard. Arachne moves its pointer by the
  mouse's steps, so its window holds the mouse after the first click
  ([DOS-WINDOW-MOUSE.md](DOS-WINDOW-MOUSE.md)). It knows no HTTPS: pages
  made for old computers, such as `http://frogfind.com` or
  `http://68k.news`, work.
  When the first try of a page ends in "Can't open connection" and `R`
  loads it, the server refused Arachne's request: Arachne 1.99 ends its line
  `Connection: Keep-Alive` with a line feed alone, which a strict server
  (`info.cern.ch`, any newer Apache) answers with "400 Bad Request", and a
  reload leaves the line out. `HTTPKeepAlive No` in `ARACHNE.CFG`, or
  "Disable KeepAlive" on its network options, leaves it out always.
- **Terminal programs** (Telix, Telemate, Qmodem): `ATDT host:port` to a
  BBS that is reachable by telnet.

## Tests

- `tools/test_host_network_native.py`: the router frame by frame (DHCP,
  BOOTP, ARP, ICMP echo, DNS, UDP, TCP with lost segments, a reset for a closed
  port) and the modem command by command (dialing, `+++`, `ATO`, `ATH`,
  `BUSY`, `NO CARRIER`), against servers of the host.
- `tools/test_dos_network_host.py`: a DOS program on each way, started
  from a PIF with the option: `tools/dos_modem_fixture.asm` programs COM1's
  UART and dials, `tools/dos_packet_fixture.asm` finds the driver, asks
  DHCP and connects through 10.0.2.2; both reach a server of the host.
