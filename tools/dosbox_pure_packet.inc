// SPDX-License-Identifier: GPL-2.0-or-later
// NEO98: the packet driver of a network card, for DOS programs with a TCP/IP
// stack of their own (mTCP, Watt-32, a game's own). tools/build_dosbox_pure.py
// copies this file into the patched clone as neo98_packet.inc; the patched
// dosbox_pure_libretro.cpp includes it.
// The interface is FTP Software's Packet Driver Specification 1.11, basic
// functions, class 1 (DIX Ethernet): the driver's entry is a software
// interrupt of 60h to 80h whose handler has "PKT DRVR" three bytes in, as a
// driver like NE2000.COM leaves it. There is no card behind it: the frames
// go to the host (DBP_Neo98.packet_send), whose router (tools/host_ethernet.h)
// answers them with its sockets, and come from it (packet_receive).
// A frame that arrives raises IRQ 11, as a card does, and the handler of
// that interrupt, real-mode code of the driver, makes the two calls of the
// specification to the program's receiver: AX=0 with the length in CX for a
// buffer in ES:DI, then AX=1 with the frame in DS:SI. Under the DPMI host
// the interrupt goes to real mode like any other the client has not taken.
// The driver lives in a block of DOS memory: its code, its name, the
// receiver of the next call and the table of handles, so a state of the
// machine carries all of it.
#include "neo98_dbp.h"
#include "include/mem.h"
#include "include/regs.h"
#include "include/callback.h"
#include "include/dos_inc.h"
#include "include/pic.h"
#include "include/timer.h"
#include "include/inout.h"

namespace {
enum : Bit16u {
	PktApi = 0x10,      // the callback of the software interrupt, then IRET
	PktReceiver = 0x30, // the far address of the receiver for the next call
	PktName = 0x40,     // what driver_info names
	PktIsr = 0x60,      // the handler of the interrupt
	PktHandles = 0x100, // the handles, PktHandleSize bytes each
	PktHandleCount = 16,
	PktHandleSize = 16, // +0 used, +1 length of the type, +2 type (8), +10 receiver, +14 PSP
	PktParagraphs = (PktHandles + PktHandleCount * PktHandleSize) / 16,
};
// The errors of the specification, in DH with the carry.
enum : Bit8u { PktBadHandle = 1, PktNoClass = 2, PktNoType = 3, PktNoNumber = 4, PktBadType = 5, PktCantTerminate = 7,
               PktNoSpace = 9, PktTypeInUse = 10, PktBadCommand = 11, PktCantSend = 12 };
const unsigned PktIrq = 11;

struct Neo98Packet
{
	Bit16u seg;
	Bit16u cb_api, cb_peek, cb_copy;
	// The frame between the two calls of the receiver, and its handle.
	Bit8u frame[1514];
	unsigned length;
	bool held;
	unsigned handle;
};
Neo98Packet neo98_packet;

PhysPt PktHandle(unsigned i) { return PhysMake(neo98_packet.seg, (Bit16u)(PktHandles + i * PktHandleSize)); }
bool PktAnyHandle()
{
	for (unsigned i = 0; i < PktHandleCount; ++i) if (mem_readb(PktHandle(i))) return true;
	return false;
}
void PktFail(Bit8u code) { reg_dh = code; CALLBACK_SCF(true); }

void PktWriteCallback(PhysPt at, Bit16u callback)
{
	phys_writeb(at, 0xfe); phys_writeb(at + 1, 0x38); phys_writew(at + 2, callback);
}

// The software interrupt: AH the function.
Bitu PktApiEntry()
{
	Neo98Packet &p = neo98_packet;
	CALLBACK_SCF(false);
	const Bit8u function = reg_ah;
	switch (function)
	{
	case 1: // driver_info
		reg_bx = 1;   // version of the driver
		reg_ch = 1;   // class: DIX Ethernet
		reg_dx = 1;   // type
		reg_cl = 0;   // number
		SegSet16(ds, p.seg);
		reg_si = PktName;
		reg_al = 1;   // basic functions
		return CBRET_NONE;
	case 2: // access_type: AL class, BX type, DL number, DS:SI type, CX its length, ES:DI receiver
	{
		if (reg_al != 1) { PktFail(PktNoClass); return CBRET_NONE; }
		if (reg_dl != 0) { PktFail(PktNoNumber); return CBRET_NONE; }
		if (reg_cx > 8) { PktFail(PktBadType); return CBRET_NONE; }
		Bit8u type[8] = {};
		for (unsigned i = 0; i < reg_cx; ++i) type[i] = mem_readb(PhysMake(SegValue(ds), (Bit16u)(reg_si + i)));
		int free_slot = -1;
		for (unsigned i = 0; i < PktHandleCount; ++i)
		{
			const PhysPt h = PktHandle(i);
			if (!mem_readb(h)) { if (free_slot < 0) free_slot = (int)i; continue; }
			// The same type twice: the first has it.
			if (mem_readb(h + 1) != reg_cx) continue;
			bool same = true;
			for (unsigned k = 0; k < reg_cx; ++k) same &= mem_readb(h + 2 + k) == type[k];
			if (same) { PktFail(PktTypeInUse); return CBRET_NONE; }
		}
		if (free_slot < 0) { PktFail(PktNoSpace); return CBRET_NONE; }
		const PhysPt h = PktHandle((unsigned)free_slot);
		mem_writeb(h, 1);
		mem_writeb(h + 1, (Bit8u)reg_cx);
		for (unsigned k = 0; k < 8; ++k) mem_writeb(h + 2 + k, type[k]);
		mem_writew(h + 10, reg_di);
		mem_writew(h + 12, SegValue(es));
		mem_writew(h + 14, dos.psp());
		reg_ax = (Bit16u)(free_slot + 1);
		return CBRET_NONE;
	}
	case 3: // release_type: BX handle
	case 5: // terminate: the handle goes, the driver stays
	{
		if (!reg_bx || reg_bx > PktHandleCount || !mem_readb(PktHandle(reg_bx - 1u))) { PktFail(PktBadHandle); return CBRET_NONE; }
		mem_writeb(PktHandle(reg_bx - 1u), 0);
		if (function == 5) PktFail(PktCantTerminate);
		return CBRET_NONE;
	}
	case 4: // send_pkt: DS:SI, CX
	{
		if (reg_cx < 14 || reg_cx > sizeof p.frame) { PktFail(PktCantSend); return CBRET_NONE; }
		Bit8u out[1514];
		MEM_BlockRead(PhysMake(SegValue(ds), reg_si), out, reg_cx);
		if (DBP_Neo98.packet_send) DBP_Neo98.packet_send(DBP_Neo98.packet_owner, out, reg_cx);
		return CBRET_NONE;
	}
	case 6: // get_address: BX handle, ES:DI, CX
	{
		if (reg_cx < 6) { PktFail(PktNoSpace); return CBRET_NONE; }
		for (unsigned i = 0; i < 6; ++i) mem_writeb(PhysMake(SegValue(es), (Bit16u)(reg_di + i)), DBP_Neo98.packet_mac[i]);
		reg_cx = 6;
		return CBRET_NONE;
	}
	case 7: // reset_interface
		return CBRET_NONE;
	default:
		PktFail(PktBadCommand);
		return CBRET_NONE;
	}
}

// The handler of the interrupt asks for the next frame somebody takes: DX=1
// with AX=0, BX the handle and CX the length for the first call of its
// receiver; DX=0 when none is left.
bool PktTake()
{
	Neo98Packet &p = neo98_packet;
	if (!p.held)
	{
		p.length = DBP_Neo98.packet_receive ? DBP_Neo98.packet_receive(DBP_Neo98.packet_owner, p.frame, sizeof p.frame) : 0;
		if (p.length < 14) return false;
		p.held = true;
	}
	return true;
}
Bitu PktPeekEntry()
{
	Neo98Packet &p = neo98_packet;
	reg_dx = 0;
	while (PktTake())
	{
		for (unsigned i = 0; i < PktHandleCount; ++i)
		{
			const PhysPt h = PktHandle(i);
			if (!mem_readb(h)) continue;
			const unsigned n = mem_readb(h + 1);
			bool match = n <= p.length - 12;
			for (unsigned k = 0; match && k < n; ++k) match = mem_readb(h + 2 + k) == p.frame[12 + k];
			if (!match) continue;
			real_writew(p.seg, PktReceiver, mem_readw(h + 10));
			real_writew(p.seg, PktReceiver + 2, mem_readw(h + 12));
			p.handle = i + 1;
			reg_ax = 0;
			reg_bx = (Bit16u)p.handle;
			reg_cx = (Bit16u)p.length;
			reg_dx = 1;
			return CBRET_NONE;
		}
		// Nobody takes its type.
		p.held = false;
	}
	return CBRET_NONE;
}
// The receiver answered ES:DI: the frame goes there and the second call
// follows (DX=1), or it is dropped for a null buffer (DX=0).
Bitu PktCopyEntry()
{
	Neo98Packet &p = neo98_packet;
	reg_dx = 0;
	if (!p.held) return CBRET_NONE;
	p.held = false;
	if (!SegValue(es) && !reg_di) return CBRET_NONE;
	MEM_BlockWrite(PhysMake(SegValue(es), reg_di), p.frame, p.length);
	SegSet16(ds, SegValue(es));
	reg_si = reg_di;
	reg_cx = (Bit16u)p.length;
	reg_bx = (Bit16u)p.handle;
	reg_ax = 1;
	reg_dx = 1;
	return CBRET_NONE;
}

// Once a millisecond: a frame that waits raises the interrupt until the
// handler has taken it; without a handle the frames are dropped.
void PktTick()
{
	Neo98Packet &p = neo98_packet;
	if (!p.seg) return;
	if (!PktAnyHandle())
	{
		p.held = false;
		Bit8u drop[1514];
		while (DBP_Neo98.packet_receive && DBP_Neo98.packet_receive(DBP_Neo98.packet_owner, drop, sizeof drop)) {}
		return;
	}
	if (PktTake()) PIC_ActivateIRQ(PktIrq);
}
} // namespace

// Called when the machine starts, after the DPMI host.
static void DBP_Neo98PacketInstall()
{
	Neo98Packet &p = neo98_packet;
	memset(&p, 0, sizeof p);
	const unsigned vector = DBP_Neo98.packet_vector;
	if (vector < 0x60 || vector > 0x80 || !DBP_Neo98.packet_send || !DBP_Neo98.packet_receive) return;
	p.seg = DOS_GetMemory(PktParagraphs);
	for (Bit16u i = 0; i < PktParagraphs * 16; ++i) real_writeb(p.seg, i, 0);
	p.cb_api = (Bit16u)CALLBACK_Allocate();
	CALLBACK_Setup(p.cb_api, PktApiEntry, CB_RETF, "NEO98 packet driver");
	p.cb_peek = (Bit16u)CALLBACK_Allocate();
	CALLBACK_Setup(p.cb_peek, PktPeekEntry, CB_RETF, "NEO98 packet driver receive");
	p.cb_copy = (Bit16u)CALLBACK_Allocate();
	CALLBACK_Setup(p.cb_copy, PktCopyEntry, CB_RETF, "NEO98 packet driver copy");
	const PhysPt base = PhysMake(p.seg, 0);
	// The entry: a jump over the signature to the callback and IRET.
	phys_writeb(base + 0, 0xeb); phys_writeb(base + 1, PktApi - 2);
	phys_writeb(base + 2, 0x90);
	const char signature[] = "PKT DRVR";
	for (unsigned i = 0; i < sizeof signature; ++i) phys_writeb(base + 3 + i, (Bit8u)signature[i]);
	PktWriteCallback(base + PktApi, p.cb_api);
	phys_writeb(base + PktApi + 4, 0xcf);
	const char name[] = "Neo98 network";
	for (unsigned i = 0; i < sizeof name; ++i) phys_writeb(base + PktName + i, (Bit8u)name[i]);
	// The handler of IRQ 11:
	//   pusha / push ds / push es / cld
	// next: callback take; test dx,dx; jz done; call far [cs:receiver]
	//   callback copy; test dx,dx; jz next; call far [cs:receiver]; jmp next
	// done: the end of the interrupt at both controllers; pop es / pop ds / popa / iret
	static const Bit8u head[] = {0x60, 0x1e, 0x06, 0xfc};
	PhysPt at = base + PktIsr;
	for (Bit8u b : head) phys_writeb(at++, b);
	const PhysPt next = at;
	PktWriteCallback(at, p.cb_peek); at += 4;
	phys_writeb(at++, 0x85); phys_writeb(at++, 0xd2);
	phys_writeb(at++, 0x74); const PhysPt to_done = at++;
	phys_writeb(at++, 0x2e); phys_writeb(at++, 0xff); phys_writeb(at++, 0x1e); phys_writew(at, PktReceiver); at += 2;
	PktWriteCallback(at, p.cb_copy); at += 4;
	phys_writeb(at++, 0x85); phys_writeb(at++, 0xd2);
	phys_writeb(at++, 0x74); phys_writeb(at, (Bit8u)(next - (at + 1))); ++at;
	phys_writeb(at++, 0x2e); phys_writeb(at++, 0xff); phys_writeb(at++, 0x1e); phys_writew(at, PktReceiver); at += 2;
	phys_writeb(at++, 0xeb); phys_writeb(at, (Bit8u)(next - (at + 1))); ++at;
	phys_writeb(to_done, (Bit8u)(at - (to_done + 1)));
	static const Bit8u tail[] = {0xb0, (Bit8u)(0x60 | (PktIrq - 8)), 0xe6, 0xa0, 0xb0, 0x62, 0xe6, 0x20, 0x07, 0x1f, 0x61, 0xcf};
	for (Bit8u b : tail) phys_writeb(at++, b);
	RealSetVec((Bit8u)vector, RealMake(p.seg, 0));
	RealSetVec((Bit8u)(0x70 + PktIrq - 8), RealMake(p.seg, PktIsr));
	IO_WriteB(0xa1, IO_ReadB(0xa1) & ~(1 << (PktIrq - 8)));
	IO_WriteB(0x21, IO_ReadB(0x21) & ~(1 << 2));
	TIMER_DelTickHandler(PktTick);
	TIMER_AddTickHandler(PktTick);
	LOG_MSG("NEO98: packet driver at INT %02Xh, IRQ %u", vector, PktIrq);
}

// A program that ends takes its handles with it: its receiver is gone.
static void DBP_Neo98PacketTerminated(Bit16u psp)
{
	if (!neo98_packet.seg) return;
	for (unsigned i = 0; i < PktHandleCount; ++i)
		if (mem_readb(PktHandle(i)) && mem_readw(PktHandle(i) + 14) == psp) mem_writeb(PktHandle(i), 0);
}
