// SPDX-License-Identifier: GPL-2.0-or-later
// Included by the patched libretro adapter: WINOLDAP's clipboard for DOS
// programs, INT 2Fh AX=1700h to 170Ah, as Windows 95 and 98 answer it
// (docs/DOS-WINDOW-CLIPBOARD.md).
//
//   1700h  the version: AX=0002h (AX=1700h would say there is none)
//   1701h  open                         AX nonzero when done
//   1702h  empty                        AX
//   1703h  set data: DX the format, ES:BX the data, SI:CX its size; AX
//   1704h  the size of format DX, rounded up as the global heap of
//          Windows rounds a block: DX:AX, 0 without it
//   1705h  the data of format DX to ES:BX, the whole block; AX
//   1708h  close                        AX
//   1709h  compact: DX:AX the largest free block
//   170Ah  GetDeviceCaps of the display, the index in DX: AX
//
// The version is the core's answer; every other call goes to the Windows
// side of the window, which makes it with the clipboard functions of USER
// (src/x86_dos_vm.cpp, DosVmClipboardCall), and the program waits for its
// answer while the machine goes on, as it waits for WINOLDAP's.
#include "include/mem.h"

// One call to the Windows side: its data for 1703h in the buffer before,
// the answer after. False when no answer came: the host has no window for
// the machine, or the machine stops.
static bool DBP_Neo98ClipboardAsk(unsigned function, unsigned format, unsigned size)
{
	if (!DBP_Neo98.clip_buffer || !DBP_Neo98.clip_capacity) return false;
	DBP_Neo98.clip_function = function;
	DBP_Neo98.clip_format = format;
	DBP_Neo98.clip_size = size;
	DBP_Neo98.clip_ax = DBP_Neo98.clip_dx = DBP_Neo98.clip_length = 0;
	const unsigned request = DBP_Neo98.clip_request + 1;
	__atomic_store_n(&DBP_Neo98.clip_request, request, __ATOMIC_RELEASE);
	// Ten seconds of frames at most: a window that is going away answers
	// nothing.
	const Bit32u start = dbp_framecount;
	while (__atomic_load_n(&DBP_Neo98.clip_answered, __ATOMIC_ACQUIRE) != request)
	{
		if (first_shell->exit || dbp_framecount - start > 700) return false;
		CALLBACK_Idle();
	}
	return true;
}

static bool DBP_Neo98Clipboard()
{
	if (!DBP_Neo98.active || reg_ah != 0x17) return false;
	const unsigned function = reg_al;
	switch (function)
	{
	case 0x00:
		reg_ax = 0x0002;
		return true;
	case 0x01: case 0x02: case 0x08:
		reg_ax = DBP_Neo98ClipboardAsk(function, 0, 0) ? (Bit16u)DBP_Neo98.clip_ax : 0;
		return true;
	case 0x03:
	{
		const Bit32u size = (Bit32u)reg_si << 16 | reg_cx;
		if (size > DBP_Neo98.clip_capacity) { reg_ax = 0; return true; }
		MEM_BlockRead(SegPhys(es) + reg_bx, DBP_Neo98.clip_buffer, size);
		reg_ax = DBP_Neo98ClipboardAsk(function, reg_dx, size) ? (Bit16u)DBP_Neo98.clip_ax : 0;
		return true;
	}
	case 0x04: case 0x09:
	{
		const unsigned argument = function == 0x04 ? reg_dx : ((Bit32u)reg_si << 16 | reg_cx);
		const bool answered = DBP_Neo98ClipboardAsk(function, function == 0x04 ? argument : 0, function == 0x09 ? argument : 0);
		reg_ax = answered ? (Bit16u)DBP_Neo98.clip_ax : 0;
		reg_dx = answered ? (Bit16u)DBP_Neo98.clip_dx : 0;
		return true;
	}
	case 0x05:
	{
		const bool answered = DBP_Neo98ClipboardAsk(function, reg_dx, 0);
		reg_ax = answered ? (Bit16u)DBP_Neo98.clip_ax : 0;
		const unsigned length = DBP_Neo98.clip_length;
		if (answered && reg_ax && length <= DBP_Neo98.clip_capacity)
			MEM_BlockWrite(SegPhys(es) + reg_bx, DBP_Neo98.clip_buffer, length);
		return true;
	}
	case 0x0a:
		reg_ax = DBP_Neo98ClipboardAsk(function, reg_dx, 0) ? (Bit16u)DBP_Neo98.clip_ax : 0;
		return true;
	}
	return false;
}
