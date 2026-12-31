// SPDX-License-Identifier: GPL-2.0-or-later
// The DOS drive whose files the host keeps (tools/dosbox_pure_neo98.h,
// Neo98DbpFiles). tools/build_dosbox_pure.py copies this file into the clone
// of the core as neo98_files.inc; the patched dosbox_pure_libretro.cpp
// includes it.
// The write layer of a game machine is one thing to Windows and DOS programs
// alike: a file a Windows program deleted is gone
// for a DOS program at once, and the other way round, because both ask the
// same provider of the host. This drive therefore keeps no directory cache
// and no file contents. A search takes the names of its directory when it
// starts, so "DEL *.*" sees every file once.
#include "src/dos/drives.h"
#include <time.h>
#include <string>
#include <vector>

namespace
{
// The codes the host answers with, as DOS names them.
Bit16u Neo98DosError(unsigned code)
{
	switch (code)
	{
		case 2: return DOSERR_FILE_NOT_FOUND;
		case 3: return DOSERR_PATH_NOT_FOUND;
		case 80: case 183: return DOSERR_FILE_ALREADY_EXISTS;
		default: return DOSERR_ACCESS_DENIED;
	}
}

struct Neo98File : public DOS_File
{
	Neo98File(const Neo98DbpFiles& _files, const char* _path, const Neo98DbpEntry& entry, Bit32u _flags, const char* dos_name) : files(_files), path(_path), pos(0)
	{
		date = (Bit16u)entry.date;
		time = (Bit16u)entry.time;
		attr = (Bit16u)entry.attributes;
		flags = _flags;
		SetName(dos_name);
		open = true;
		files.retain(files.owner, path.c_str());
	}
	~Neo98File() { if (open) { files.release(files.owner, path.c_str()); open = false; } }

	virtual bool Read(Bit8u* data, Bit16u* size)
	{
		if (!OPEN_IS_READING(flags)) return FALSE_SET_DOSERR(ACCESS_DENIED);
		unsigned done = 0;
		if (unsigned e = files.read(files.owner, path.c_str(), pos, data, *size, done)) { dos.errorcode = Neo98DosError(e); return false; }
		*size = (Bit16u)done;
		pos += done;
		return true;
	}
	virtual bool Write(Bit8u* data, Bit16u* size)
	{
		if (!OPEN_IS_WRITING(flags)) return FALSE_SET_DOSERR(ACCESS_DENIED);
		unsigned done = 0, e;
		// A write of no bytes cuts or extends the file at the position.
		if (!*size) e = files.resize(files.owner, path.c_str(), pos);
		else e = files.write(files.owner, path.c_str(), pos, data, *size, done);
		if (e && !done) { dos.errorcode = Neo98DosError(e); return false; }
		*size = (Bit16u)done;
		pos += done;
		return true;
	}
	virtual bool Seek(Bit32u* at, Bit32u type)
	{
		Bit32s to = 0;
		switch (type)
		{
			case DOS_SEEK_SET: to = (Bit32s)*at; break;
			case DOS_SEEK_CUR: to = (Bit32s)*at + (Bit32s)pos; break;
			case DOS_SEEK_END:
			{
				Neo98DbpEntry entry;
				if (!files.find(files.owner, path.c_str(), entry)) return FALSE_SET_DOSERR(ACCESS_DENIED);
				to = (Bit32s)entry.size + (Bit32s)*at;
				break;
			}
			default: return FALSE_SET_DOSERR(FUNCTION_NUMBER_INVALID);
		}
		if (to < 0) to = 0;
		*at = pos = (Bit32u)to;
		return true;
	}
	virtual bool Close()
	{
		if (refCtr == 1 && open)
		{
			if (newtime) { files.set_time(files.owner, path.c_str(), date, time); newtime = false; }
			files.release(files.owner, path.c_str());
			open = false;
		}
		return true;
	}
	virtual Bit16u GetInformation(void) { return 0; }

	const Neo98DbpFiles& files;
	std::string path;
	Bit32u pos;
};

struct neo98Drive : public DOS_Drive
{
	neo98Drive(const Neo98DbpFiles& _files, char letter) : files(_files), next_search(0)
	{
		label.SetLabel(files.label[0] ? files.label : "NEO98", false, true);
		snprintf(info, sizeof(info), "NEO98 %c:", letter);
	}
	virtual ~neo98Drive() { ForceCloseAll(); }

	virtual bool FileOpen(DOS_File** file, char* name, Bit32u flags)
	{
		if (!OPEN_CHECK_ACCESS_CODE(flags)) return FALSE_SET_DOSERR(ACCESS_CODE_INVALID);
		DOSPATH_REMOVE_ENDINGDOTS_KEEP(name);
		Neo98DbpEntry entry;
		if (!files.find(files.owner, name, entry) || (entry.attributes & DOS_ATTR_DIRECTORY)) return FALSE_SET_DOSERR(FILE_NOT_FOUND);
		if (OPEN_IS_WRITING(flags) && (entry.attributes & DOS_ATTR_READ_ONLY)) return FALSE_SET_DOSERR(ACCESS_DENIED);
		*file = new Neo98File(files, name, entry, flags, name_org);
		return true;
	}
	virtual bool FileCreate(DOS_File** file, char* path, Bit16u attributes)
	{
		DOSPATH_REMOVE_ENDINGDOTS_KEEP(path);
		if ((attributes & DOS_ATTR_DIRECTORY) || !*path) return FALSE_SET_DOSERR(ACCESS_DENIED);
		Neo98DbpEntry entry;
		unsigned e;
		if (files.find(files.owner, path, entry))
		{
			if (entry.attributes & (DOS_ATTR_DIRECTORY | DOS_ATTR_READ_ONLY)) return FALSE_SET_DOSERR(ACCESS_DENIED);
			e = files.resize(files.owner, path, 0);
		}
		else e = files.create(files.owner, path, (attributes & 0x27) | DOS_ATTR_ARCHIVE, false);
		if (e) { dos.errorcode = Neo98DosError(e); return false; }
		if (!files.find(files.owner, path, entry)) return FALSE_SET_DOSERR(ACCESS_DENIED);
		*file = new Neo98File(files, path, entry, OPEN_READWRITE, path_org);
		return true;
	}
	virtual bool FileUnlink(char* path)
	{
		DOSPATH_REMOVE_ENDINGDOTS(path);
		Neo98DbpEntry entry;
		if (!files.find(files.owner, path, entry) || (entry.attributes & DOS_ATTR_DIRECTORY)) return FALSE_SET_DOSERR(FILE_NOT_FOUND);
		if (entry.attributes & DOS_ATTR_READ_ONLY) return FALSE_SET_DOSERR(ACCESS_DENIED);
		if (unsigned e = files.remove(files.owner, path, false)) { dos.errorcode = Neo98DosError(e); return false; }
		return true;
	}
	virtual bool RemoveDir(char* path)
	{
		DOSPATH_REMOVE_ENDINGDOTS(path);
		Neo98DbpEntry entry;
		if (!*path || !files.find(files.owner, path, entry) || !(entry.attributes & DOS_ATTR_DIRECTORY)) return FALSE_SET_DOSERR(PATH_NOT_FOUND);
		if (unsigned e = files.remove(files.owner, path, true)) { dos.errorcode = Neo98DosError(e); return false; }
		return true;
	}
	virtual bool MakeDir(char* path)
	{
		DOSPATH_REMOVE_ENDINGDOTS(path);
		if (!*path) return FALSE_SET_DOSERR(ACCESS_DENIED);
		if (unsigned e = files.create(files.owner, path, DOS_ATTR_DIRECTORY, true)) { dos.errorcode = (e == 183 ? DOSERR_ACCESS_DENIED : Neo98DosError(e)); return false; }
		return true;
	}
	virtual bool TestDir(char* path)
	{
		DOSPATH_REMOVE_ENDINGDOTS(path);
		Neo98DbpEntry entry;
		return !*path || (files.find(files.owner, path, entry) && (entry.attributes & DOS_ATTR_DIRECTORY));
	}
	virtual bool FindFirst(char* path, DOS_DTA& dta, bool fcb_findfirst)
	{
		DOSPATH_REMOVE_ENDINGDOTS(path);
		if (!TestDir(path)) return FALSE_SET_DOSERR(PATH_NOT_FOUND);
		// A search that is never read to its end keeps its slot until the
		// slots have gone round once.
		const Bit16u id = next_search;
		next_search = (Bit16u)((next_search + 1) % SearchSlots);
		Search& s = searches[id];
		s.entries.clear();
		s.index = 0;
		s.root = !*path;
		s.active = true;
		Neo98DbpEntry entry;
		for (unsigned i = 0; files.child(files.owner, path, i, entry); i++)
			if (entry.name[0]) s.entries.push_back(entry);
		if (!s.root)
		{
			Neo98DbpEntry self;
			if (files.find(files.owner, path, self)) { s.date = self.date; s.time = self.time; }
		}
		dta.SetDirID(id);
		if (DriveFindDriveVolume(this, path, dta, fcb_findfirst)) return true;
		return FindNext(dta);
	}
	virtual bool FindNext(DOS_DTA& dta)
	{
		if (dta.GetDirID() >= SearchSlots) return FALSE_SET_DOSERR(ACCESS_DENIED);
		Search& s = searches[dta.GetDirID()];
		if (!s.active) return FALSE_SET_DOSERR(NO_MORE_FILES);
		Bit8u attr; char pattern[DOS_NAMELENGTH_ASCII];
		dta.GetSearchParams(attr, pattern);
		while (s.index < 2)
		{
			const char* dotted = (s.index++ ? ".." : ".");
			if (s.root || !DTA_PATTERN_MATCH(dotted, pattern) || !(attr & DOS_ATTR_DIRECTORY)) continue;
			dta.SetResult(dotted, 0, (Bit16u)s.date, (Bit16u)s.time, DOS_ATTR_DIRECTORY);
			return true;
		}
		while (s.index - 2 < s.entries.size())
		{
			const Neo98DbpEntry& e = s.entries[s.index++ - 2];
			if (!DTA_PATTERN_MATCH(e.name, pattern)) continue;
			if (~attr & (Bit8u)e.attributes & (DOS_ATTR_DIRECTORY | DOS_ATTR_HIDDEN | DOS_ATTR_SYSTEM)) continue;
			dta.SetResult(e.name, (e.attributes & DOS_ATTR_DIRECTORY) ? 0 : e.size, (Bit16u)e.date, (Bit16u)e.time, (Bit8u)e.attributes);
			return true;
		}
		s.active = false;
		s.entries.clear();
		return FALSE_SET_DOSERR(NO_MORE_FILES);
	}
	virtual bool GetFileAttr(char* name, Bit16u* attr)
	{
		DOSPATH_REMOVE_ENDINGDOTS(name);
		if (!*name) { *attr = DOS_ATTR_DIRECTORY; return true; }
		Neo98DbpEntry entry;
		if (!files.find(files.owner, name, entry)) return FALSE_SET_DOSERR(FILE_NOT_FOUND);
		*attr = (Bit16u)entry.attributes;
		return true;
	}
	virtual bool Rename(char* oldpath, char* newpath)
	{
		DOSPATH_REMOVE_ENDINGDOTS(oldpath);
		DOSPATH_REMOVE_ENDINGDOTS(newpath);
		Neo98DbpEntry entry;
		if (!files.find(files.owner, oldpath, entry)) return FALSE_SET_DOSERR(FILE_NOT_FOUND);
		if (unsigned e = files.rename(files.owner, oldpath, newpath)) { dos.errorcode = Neo98DosError(e); return false; }
		return true;
	}
	virtual bool AllocationInfo(Bit16u* _bytes_sector, Bit8u* _sectors_cluster, Bit16u* _total_clusters, Bit16u* _free_clusters)
	{
		// What a DOS program can count: at most 2 GiB in clusters of 32 KiB.
		unsigned long long total = 0, available = 0;
		files.space(files.owner, total, available);
		const unsigned long long cap = 0x7fff0000ull, cluster = 512 * 64;
		if (total > cap) total = cap;
		if (available > total) available = total;
		*_bytes_sector = 512;
		*_sectors_cluster = 64;
		*_total_clusters = (Bit16u)(total / cluster);
		*_free_clusters = (Bit16u)(available / cluster);
		return true;
	}
	virtual bool FileExists(const char* name)
	{
		DOSPATH_REMOVE_ENDINGDOTS(name);
		Neo98DbpEntry entry;
		return files.find(files.owner, name, entry) && !(entry.attributes & DOS_ATTR_DIRECTORY);
	}
	virtual bool FileStat(const char* name, FileStat_Block* const stat_block)
	{
		DOSPATH_REMOVE_ENDINGDOTS(name);
		Neo98DbpEntry entry;
		if (!files.find(files.owner, name, entry)) return false;
		stat_block->attr = (Bit16u)entry.attributes;
		stat_block->size = (entry.attributes & DOS_ATTR_DIRECTORY) ? 0 : entry.size;
		stat_block->date = (Bit16u)entry.date;
		stat_block->time = (Bit16u)entry.time;
		return true;
	}
	virtual Bit8u GetMediaByte(void) { return 0xF8; }
	virtual bool isRemote(void) { return false; }
	virtual bool isRemovable(void) { return false; }
	virtual Bits UnMount(void) { delete this; return 0; }

	enum { SearchSlots = 512 };
	struct Search
	{
		std::vector<Neo98DbpEntry> entries;
		size_t index;
		unsigned date, time;
		bool root, active;
		Search() : index(0), date(0), time(0), root(false), active(false) {}
	};
	const Neo98DbpFiles& files;
	Search searches[SearchSlots];
	Bit16u next_search;
};
}

// NEO98: the long file names of a DOS box of Windows 98 (INT 21h AX=71xxh),
// on the drives the host keeps. DOS itself knows the 8.3 names (the
// aliases of the host's volume); a long name is resolved one component at a
// time by the provider, which takes a long name or its alias alike, and the
// call is carried out with the 8.3 path or, where a new name is made, with
// the long one. Measured in Windows 98 SE with tools/dos_dpmi_api_fixture.asm
// (docs/DOS-WINDOW-MEMORY.md).
namespace
{
struct LfnPath
{
	Bit8u drive = 0;
	neo98Drive* nd = NULL;
	std::string shortp, longp; // relative to the root, components joined by '\'
	bool exists = false;
	Neo98DbpEntry entry;
	std::string last;          // the last component as given
};

bool LfnSeparator(char c) { return c == '\\' || c == '/'; }

std::vector<std::string> LfnSplit(const char* s)
{
	std::vector<std::string> parts;
	std::string part;
	for (;; ++s)
	{
		if (!*s || LfnSeparator(*s))
		{
			if (!part.empty()) parts.push_back(part);
			part.clear();
			if (!*s) break;
			continue;
		}
		part += *s;
	}
	return parts;
}

std::string LfnJoin(const std::string& a, const std::string& b) { return a.empty() ? b : a + "\\" + b; }

std::string LfnLongOf(const Neo98DbpEntry& e) { return e.long_name[0] ? e.long_name : e.name; }

// A drive DOSBox keeps itself, of a host directory (D: and the others, and
// C: without a folder of its own): its long names are the names of the host
// files, its 8.3 names the ones DOSBox gives them, as a search of DOS finds
// them. COMMAND.COM also uses these searches on an ISO, even when
// the disc has only 8.3 names.
bool LfnListed(Bit8u drive)
{
	DOS_Drive* d = drive < DOS_DRIVES ? Drives[drive] : NULL;
	return d && (dynamic_cast<localDrive*>(d) || dynamic_cast<unionDrive*>(d) || dynamic_cast<isoDrive*>(d));
}
// The entries of the directory `shortdir` (8.3, below the root) of such a
// drive, with their long names; "." and ".." as the drive gives them.
void LfnDriveList(Bit8u drive, const std::string& shortdir, std::vector<Neo98DbpEntry>& out)
{
	out.clear();
	DOS_Drive* d = Drives[drive];
	const RealPt saved = dos.dta();
	const Bit16u error = dos.errorcode;
	dos.dta(dos.tables.tempdta);
	DOS_DTA dta(dos.dta());
	char pattern[] = "*.*";
	dta.SetupSearch(drive, (Bit8u)(0xff & ~DOS_ATTR_VOLUME), pattern);
	std::vector<char> dir(shortdir.begin(), shortdir.end());
	dir.push_back(0);
	for (bool more = d->FindFirst(&dir[0], dta); more; more = d->FindNext(dta))
	{
		char name[DOS_NAMELENGTH_ASCII]; Bit32u size; Bit16u date, time; Bit8u attr;
		dta.GetResult(name, size, date, time, attr);
		if (attr & DOS_ATTR_VOLUME) continue;
		Neo98DbpEntry e;
		safe_strncpy(e.name, name, sizeof e.name);
		e.attributes = attr; e.size = size; e.date = date; e.time = time;
		if (d->isRemovable() && !(attr & DOS_ATTR_DIRECTORY)) e.attributes |= DOS_ATTR_READ_ONLY;
		char longname[256];
		if (strcmp(name, ".") && strcmp(name, "..") && d->GetLongFileName(LfnJoin(shortdir, name).c_str(), longname))
			safe_strncpy(e.long_name, longname, sizeof e.long_name);
		out.push_back(e);
	}
	dos.dta(saved);
	dos.errorcode = error;
}
// One entry of such a directory by its long or its 8.3 name.
bool LfnFindIn(Bit8u drive, const std::string& shortdir, const std::string& name, Neo98DbpEntry& out)
{
	std::vector<Neo98DbpEntry> list;
	LfnDriveList(drive, shortdir, list);
	for (size_t i = 0; i < list.size(); ++i)
		if (!strcasecmp(list[i].name, name.c_str()) || (list[i].long_name[0] && !strcasecmp(list[i].long_name, name.c_str())))
		{
			out = list[i];
			return true;
		}
	return false;
}

// The path of a call: its drive, its 8.3 path and its long path. With
// `last_missing` the last component need not exist (a name to make).
bool LfnResolve(const char* name, LfnPath& out, bool last_missing)
{
	const char* s = name;
	while (*s == ' ') ++s;
	out.drive = DOS_GetDefaultDrive();
	if (s[0] && s[1] == ':')
	{
		const char letter = (char)((s[0] >= 'a' && s[0] <= 'z') ? s[0] - 32 : s[0]);
		if (letter < 'A' || letter > 'Z') { DOS_SetError(DOSERR_INVALID_DRIVE); return false; }
		out.drive = (Bit8u)(letter - 'A');
		s += 2;
	}
	if (out.drive >= DOS_DRIVES || !Drives[out.drive]) { DOS_SetError(DOSERR_INVALID_DRIVE); return false; }
	out.nd = dynamic_cast<neo98Drive*>(Drives[out.drive]);
	std::vector<std::string> parts;
	if (!LfnSeparator(*s)) parts = LfnSplit(Drives[out.drive]->curdir);
	std::vector<std::string> given = LfnSplit(s);
	for (size_t i = 0; i < given.size(); ++i)
	{
		if (given[i] == ".") continue;
		if (given[i] == "..") { if (!parts.empty()) parts.pop_back(); continue; }
		parts.push_back(given[i]);
	}
	out.shortp.clear(); out.longp.clear(); out.exists = true;
	out.last = parts.empty() ? std::string() : parts.back();
	out.entry = Neo98DbpEntry();
	if (!out.nd && !LfnListed(out.drive))
	{
		// A drive of the machine itself (Z:): its names are 8.3 ones.
		for (size_t i = 0; i < parts.size(); ++i) out.shortp = out.longp = LfnJoin(out.shortp, parts[i]);
		return true;
	}
	for (size_t i = 0; i < parts.size(); ++i)
	{
		Neo98DbpEntry e;
		const std::string probe = LfnJoin(out.shortp, parts[i]);
		const bool is_last = (i + 1 == parts.size());
		const bool found = out.nd ? out.nd->files.find(out.nd->files.owner, probe.c_str(), e)
		                          : LfnFindIn(out.drive, out.shortp, parts[i], e);
		if (!found || !e.name[0])
		{
			if (is_last && last_missing)
			{
				out.exists = false;
				out.longp = LfnJoin(out.longp, parts[i]);
				return true;
			}
			DOS_SetError(is_last ? DOSERR_FILE_NOT_FOUND : DOSERR_PATH_NOT_FOUND);
			return false;
		}
		if (!is_last && !(e.attributes & DOS_ATTR_DIRECTORY)) { DOS_SetError(DOSERR_PATH_NOT_FOUND); return false; }
		out.shortp = LfnJoin(out.shortp, e.name);
		out.longp = LfnJoin(out.longp, LfnLongOf(e));
		if (is_last) out.entry = e;
	}
	return true;
}
// "C:\SHORT\PATH", as DOS takes it.
std::string LfnDos(const LfnPath& p) { return std::string(1, (char)('A' + p.drive)) + ":\\" + p.shortp; }
// A drive whose long names these calls keep: the host's (neo98Drive) or a
// host directory DOSBox keeps (LfnListed).
bool LfnKept(const LfnPath& p) { return p.nd || LfnListed(p.drive); }
// The path, below the root, a name made anew on a drive DOSBox keeps
// takes: its folders by their 8.3 names, the new name as it was given.
std::vector<char> LfnNewPath(const LfnPath& p)
{
	const std::string path = LfnJoin(p.shortp, p.last);
	std::vector<char> out(path.begin(), path.end());
	out.push_back(0);
	return out;
}

bool LfnMatch(const char* pattern, const char* name)
{
	for (;;)
	{
		const char p = *pattern;
		if (!p) return !*name;
		if (p == '*')
		{
			while (*pattern == '*') ++pattern;
			// "*.*" and ".*" at the end also take a name without a dot.
			if (pattern[0] == '.' && pattern[1] == '*' && !pattern[2] && !strchr(name, '.')) return true;
			if (!*pattern) return true;
			for (const char* n = name; *n; ++n)
				if (LfnMatch(pattern, n)) return true;
			return LfnMatch(pattern, "");
		}
		if (!*name)
		{
			// Trailing "?" and ".*" match nothing left.
			while (*pattern == '?' || *pattern == '*') ++pattern;
			if (pattern[0] == '.' && (!pattern[1] || (pattern[1] == '*' && !pattern[2]))) return true;
			return !*pattern;
		}
		if (p != '?')
		{
			const char a = (char)((p >= 'a' && p <= 'z') ? p - 32 : p);
			const char b = (char)((*name >= 'a' && *name <= 'z') ? *name - 32 : *name);
			if (a != b) return false;
		}
		++pattern; ++name;
	}
}

// 100-nanosecond units since 1601 (UTC) of a DOS date and time (local
// time), and back: Windows 98 gave 1 January 2000 0:00 UTC as 1:00 in a
// zone one hour east (71A7h).
Bit64u LfnFileTime(Bit16u date, Bit16u time, unsigned centis = 0)
{
	struct tm t = {};
	t.tm_year = 80 + (date >> 9); t.tm_mon = ((date >> 5) & 15) - 1; t.tm_mday = date & 31;
	t.tm_hour = time >> 11; t.tm_min = (time >> 5) & 63; t.tm_sec = (time & 31) * 2;
	t.tm_isdst = -1;
	if (t.tm_mon < 0) t.tm_mon = 0;
	if (t.tm_mday < 1) t.tm_mday = 1;
	const time_t when = mktime(&t);
	return ((Bit64u)((Bit64s)when + 11644473600ll)) * 10000000ull + (Bit64u)centis * 100000ull;
}
void LfnDosTime(Bit64u ft, Bit16u& date, Bit16u& time, Bit8u& centis)
{
	const Bit64s seconds = (Bit64s)(ft / 10000000ull) - 11644473600ll;
	const time_t when = (time_t)seconds;
	struct tm t = {};
	localtime_r(&when, &t);
	centis = (Bit8u)((ft / 100000ull) % 100 + (t.tm_sec & 1) * 100);
	const int year = t.tm_year + 1900;
	date = (year < 1980 || year > 2107) ? 0 : (Bit16u)(((year - 1980) << 9) | ((t.tm_mon + 1) << 5) | t.tm_mday);
	time = (Bit16u)((t.tm_hour << 11) | (t.tm_min << 5) | (t.tm_sec / 2));
}

struct LfnSearch
{
	std::vector<Neo98DbpEntry> entries;
	size_t index;
	Bit8u allowed, required, date_format, used;
	Bit16u handle;
};
enum { LfnSearchCount = 64 };
LfnSearch lfn_searches[LfnSearchCount];
// The handle of the next search: Windows 98 numbered them on, one more for
// each search and none used again after 71A1h ended it (029Ah, 029Bh,
// 029Ch, then 029Dh with 029Bh ended; the first one of a DOS box between
// 0262h and 02A1h in the measurements).
enum { LfnFirstHandle = 0x0262 };
Bit16u lfn_next_handle = LfnFirstHandle;
LfnSearch* LfnByHandle(Bit16u handle)
{
	for (unsigned i = 0; i < LfnSearchCount; ++i)
		if (lfn_searches[i].used && lfn_searches[i].handle == handle) return &lfn_searches[i];
	return NULL;
}

// The WIN32_FIND_DATA of DOS at `at`.
void LfnFindData(PhysPt at, const Neo98DbpEntry& e, bool dos_times)
{
	for (unsigned i = 0; i < 0x13e; ++i) mem_writeb(at + i, 0);
	mem_writed(at, e.attributes & 0x7f);
	if (dos_times)
		for (unsigned t = 0; t < 3; ++t) mem_writed(at + 4 + t * 8, (Bit32u)e.time | ((Bit32u)e.date << 16));
	else
	{
		const Bit64u ft = LfnFileTime((Bit16u)e.date, (Bit16u)e.time);
		for (unsigned t = 0; t < 3; ++t) { mem_writed(at + 4 + t * 8, (Bit32u)ft); mem_writed(at + 8 + t * 8, (Bit32u)(ft >> 32)); }
	}
	mem_writed(at + 0x20, (e.attributes & DOS_ATTR_DIRECTORY) ? 0 : e.size);
	const std::string name = LfnLongOf(e);
	for (size_t i = 0; i < name.size() && i < 259; ++i) mem_writeb(at + 0x2c + (PhysPt)i, (Bit8u)name[i]);
	// The 8.3 name only where the long one is not that name already.
	if (strcasecmp(e.name, name.c_str()))
		for (size_t i = 0; e.name[i] && i < 13; ++i) mem_writeb(at + 0x130 + (PhysPt)i, (Bit8u)e.name[i]);
}

bool LfnNext(LfnSearch& s, PhysPt at)
{
	while (s.index < s.entries.size())
	{
		const Neo98DbpEntry& e = s.entries[s.index++];
		const Bit8u attr = (Bit8u)e.attributes;
		if (attr & ~s.allowed & (DOS_ATTR_DIRECTORY | DOS_ATTR_HIDDEN | DOS_ATTR_SYSTEM)) continue;
		if ((attr & s.required) != s.required) continue;
		LfnFindData(at, e, s.date_format == 1);
		return true;
	}
	return false;
}

// COMMAND.COM's COPY probes the destination with 716Ch, then asks AH=59h
// why the open failed. Keep the extended error in step with AX and carry.
void LfnFail(Bit16u code) { DOS_SetError(code); reg_ax = code; CALLBACK_SCF(true); }
void LfnFailDos() { LfnFail(dos.errorcode ? dos.errorcode : DOSERR_FILE_NOT_FOUND); }
void LfnDone() { CALLBACK_SCF(false); }

std::string LfnString(PhysPt at)
{
	std::string s;
	for (unsigned i = 0; i < 260; ++i)
	{
		const char c = (char)mem_readb(at + i);
		if (!c) break;
		s += c;
	}
	return s;
}
void LfnPut(PhysPt at, const std::string& s, unsigned capacity = 261)
{
	size_t i = 0;
	for (; i < s.size() && i + 1 < capacity; ++i) mem_writeb(at + (PhysPt)i, (Bit8u)s[i]);
	mem_writeb(at + (PhysPt)i, 0);
}

// The entries of a directory, "." and ".." first where it is not the root.
void LfnList(const LfnPath& dir, std::vector<Neo98DbpEntry>& out)
{
	out.clear();
	if (!dir.nd)
	{
		if (LfnListed(dir.drive)) LfnDriveList(dir.drive, dir.shortp, out);
		return;
	}
	if (!dir.shortp.empty())
	{
		Neo98DbpEntry self;
		dir.nd->files.find(dir.nd->files.owner, dir.shortp.c_str(), self);
		Neo98DbpEntry dot;
		dot.attributes = DOS_ATTR_DIRECTORY; dot.date = self.date; dot.time = self.time;
		strcpy(dot.name, "."); out.push_back(dot);
		strcpy(dot.name, ".."); out.push_back(dot);
	}
	Neo98DbpEntry e;
	for (unsigned i = 0; dir.nd->files.child(dir.nd->files.owner, dir.shortp.c_str(), i, e); ++i)
		if (e.name[0]) out.push_back(e);
}

// The directory and the pattern of a search or a deletion with wildcards.
bool LfnSplitPattern(const char* name, LfnPath& dir, std::string& pattern)
{
	std::string text = name;
	size_t cut = text.find_last_of("\\/");
	std::string folder;
	if (cut == std::string::npos)
	{
		if (text.size() >= 2 && text[1] == ':') { folder = text.substr(0, 2); pattern = text.substr(2); }
		else pattern = text;
	}
	else
	{
		folder = text.substr(0, cut + 1);
		pattern = text.substr(cut + 1);
	}
	if (folder.empty() || (folder.size() == 2 && folder[1] == ':')) folder += ".";
	if (!LfnResolve(folder.c_str(), dir, false)) { DOS_SetError(DOSERR_PATH_NOT_FOUND); return false; }
	if (dir.exists && dir.nd && !dir.shortp.empty() && !(dir.entry.attributes & DOS_ATTR_DIRECTORY)) { DOS_SetError(DOSERR_PATH_NOT_FOUND); return false; }
	return true;
}
}

bool DBP_Neo98Active();
// INT 21h as MS-DOS 7.10 of a DOS box of Windows 98 SE answers where
// DOSBox's DOS answers otherwise, measured in real mode with
// tools/dos_dpmi_api_fixture.asm (R) and in protected mode (A, B); false
// leaves the call to DOSBox's DOS. DBP_Neo98Dos21After corrects what
// DOSBox's own answer left.
namespace
{
Bit16u neo98_after_ax = 0; // the call DBP_Neo98Dos21After corrects, 0 for none

// The drive a call names (BL: 0 the default, 1 A:), when it is one of the
// fixed drives of the session. Do not report FAT32 geometry for a CD.
bool Neo98DosDrive(Bit8u number, Bit8u& drive)
{
	drive = number ? (Bit8u)(number - 1) : DOS_GetDefaultDrive();
	return drive < DOS_DRIVES && Drives[drive] && !Drives[drive]->isRemovable() &&
	       (dynamic_cast<neo98Drive*>(Drives[drive]) || LfnListed(drive));
}
const Neo98DbpDrive* Neo98DosVolume(Bit8u drive)
{
	for (unsigned i = 0; i != DBP_Neo98.drive_count && i != Neo98DbpState::DriveCapacity; i++)
		if ((DBP_Neo98.drives[i].letter & 0x5f) == 'A' + drive) return &DBP_Neo98.drives[i];
	return NULL;
}
// The medium in bytes: the host's figures where it keeps the drive, else
// DOSBox's allocation figures.
void Neo98DosSpace(Bit8u drive, Bit64u& total, Bit64u& available)
{
	if (neo98Drive* nd = dynamic_cast<neo98Drive*>(Drives[drive]))
	{
		unsigned long long t = 0, a = 0;
		if (nd->files.space) nd->files.space(nd->files.owner, t, a);
		total = t; available = a;
		if (total) return;
	}
	Bit16u bytes = 0, total_clusters = 0, free_clusters = 0; Bit8u sectors = 0;
	Drives[drive]->AllocationInfo(&bytes, &sectors, &total_clusters, &free_clusters);
	total = (Bit64u)bytes * sectors * total_clusters;
	available = (Bit64u)bytes * sectors * free_clusters;
}
// The FAT32 geometry Windows 98 formats such a medium with, as its 440Dh
// 0860h answered for the measuring disk: 512 bytes a sector, 8 a cluster,
// 32 reserved, two FATs, 63 sectors a track, 128 heads, 2048 hidden.
struct Neo98Geometry { Bit32u sectors, fat, clusters, free_clusters, cylinders; };
Neo98Geometry Neo98DosGeometry(Bit8u drive)
{
	Bit64u total = 0, available = 0;
	Neo98DosSpace(drive, total, available);
	Neo98Geometry g;
	const Bit64u most = 0xffffffffull - 2048;
	Bit64u sectors = total / 512;
	if (sectors > most) sectors = most;
	g.sectors = (Bit32u)sectors;
	g.clusters = (Bit32u)((sectors > 32 ? sectors - 32 : 0) / 8);
	g.fat = (g.clusters * 4 + 8 + 511) / 512;
	g.clusters = (Bit32u)((sectors > 32 + 2 * (Bit64u)g.fat ? sectors - 32 - 2 * (Bit64u)g.fat : 0) / 8);
	Bit64u free_clusters = available / 4096;
	g.free_clusters = (Bit32u)(free_clusters > g.clusters ? g.clusters : free_clusters);
	const Bit64u cylinders = ((Bit64u)g.sectors + 2048) / (63 * 128);
	g.cylinders = (Bit32u)(cylinders > 0xffff ? 0xffff : cylinders);
	return g;
}
// The block of 440Dh 0860h (and 4860h): the device and its BPB.
void Neo98DosParameters(PhysPt at, Bit8u drive, bool fat32)
{
	const Neo98Geometry g = Neo98DosGeometry(drive);
	mem_writeb(at + 1, 5);                   // a fixed disk
	mem_writew(at + 2, 1);                   // not removable
	mem_writew(at + 4, (Bit16u)g.cylinders);
	mem_writeb(at + 6, 0);
	mem_writew(at + 7, 512);                 // the BPB: bytes a sector
	mem_writeb(at + 9, 8);                   // sectors a cluster
	mem_writew(at + 10, 32);                 // reserved sectors
	mem_writeb(at + 12, 2);                  // FATs
	mem_writew(at + 13, fat32 ? 0 : 512);    // root entries: 512 in the old category
	mem_writew(at + 15, 0);                  // sectors (16 bits)
	mem_writeb(at + 17, 0xf8);               // media
	mem_writew(at + 18, fat32 ? 0 : (Bit16u)g.fat); // sectors a FAT (16 bits): its low word in the old category
	mem_writew(at + 20, 63);
	mem_writew(at + 22, 128);
	mem_writed(at + 24, 2048);               // hidden sectors
	mem_writed(at + 28, g.sectors);
	if (!fat32) return;
	mem_writed(at + 32, g.fat);
	mem_writew(at + 36, 0);                  // flags
	mem_writew(at + 38, 0);                  // version
	mem_writed(at + 40, 2);                  // the root's cluster
	mem_writew(at + 44, 1);                  // FSInfo
	mem_writew(at + 46, 6);                  // the copy of the boot sector
	for (unsigned i = 0; i < 12; ++i) mem_writeb(at + 48 + i, 0);
}
}

// The standard handles of the program that starts another one, for a console
// program of Windows (Neo98DbpState::windows_standard): the console, a device
// or a file, with the place DOS has in it. Seek also writes what the file
// still has in a buffer here.
static void DBP_Neo98StandardHandles()
{
	for (unsigned i = 0; i < 3; ++i)
	{
		auto& out = DBP_Neo98.windows_standard[i];
		out = Neo98DbpState::Standard();
		out.same = i;
		const Bit8u at = RealHandle((Bit16u)i);
		if (at >= DOS_FILES || !Files[at]) continue;
		for (unsigned j = 0; j < i; ++j) if (RealHandle((Bit16u)j) == at) { out.same = j; break; }
		out.kind = Neo98DbpState::Standard::Console;
		DOS_File* f = Files[at];
		if (f->GetInformation() & 0x80)
		{
			if (f->GetInformation() & 3) continue;
			safe_strncpy(out.path, f->GetName(), sizeof out.path);
			out.read = out.write = true;
		}
		else
		{
			Bit32u at_now = 0;
			if (f->GetDrive() >= DOS_DRIVES || !f->GetName() || !f->Seek(&at_now, DOS_SEEK_CUR)) continue;
			snprintf(out.path, sizeof out.path, "%c:\\%s", 'A' + f->GetDrive(), f->GetName());
			out.position = at_now;
			out.read = OPEN_IS_READING(f->flags);
			out.write = OPEN_IS_WRITING(f->flags);
		}
		out.kind = Neo98DbpState::Standard::File;
	}
}
static void DBP_Neo98StandardHandlesBack()
{
	for (unsigned i = 0; i < 3; ++i)
	{
		const auto& in = DBP_Neo98.windows_standard[i];
		const Bit8u at = RealHandle((Bit16u)i);
		if (in.kind != Neo98DbpState::Standard::File || in.same != i || at >= DOS_FILES || !Files[at]) continue;
		Bit32u to = in.position;
		if (!(Files[at]->GetInformation() & 0x80)) Files[at]->Seek(&to, DOS_SEEK_SET);
	}
}

// Whether nobody has taken a vector: it still leads to a callback of DOSBox,
// or INT 23h to the INT 20h at the start of the shell's PSP.
bool DBP_Neo98Unhandled(Bit8u vector)
{
	const PhysPt at = Real2Phys(RealGetVec(vector));
	const Bit16u code = mem_readw(at);
	return code == 0x38fe || code == 0x20cd;
}
// Ctrl+C at a DOS call, typed or left by Break (BIOS_Neo98Break). DOS writes
// "^C" and calls INT 23h with the registers of the call. IRET begins the call
// again; RETF leaves the flags on the stack and ends the program when its
// carry is set. Without a handler the program ends.
static struct { Bit16u ss, sp, frame[3]; bool open; } neo98_ctrl_c;
static bool Neo98CtrlCFrame()
{
	for (unsigned i = 0; i < 3; ++i)
		if (real_readw(neo98_ctrl_c.ss, neo98_ctrl_c.sp + i * 2) != neo98_ctrl_c.frame[i]) return false;
	return SegValue(ss) == neo98_ctrl_c.ss;
}
static void Neo98CtrlCEnd()
{
	DOS_Terminate(dos.psp(), false, 0);
	dos.return_mode = (Bit8u)RETURN_CTRLC;
}
bool DBP_Neo98CtrlC()
{
	if (!DBP_Neo98Active()) return false;
	Bit8u text[] = {'^', 'C', 13, 10};
	Bit16u size = sizeof text;
	DOS_WriteFile(STDOUT, text, &size);
	if (DBP_Neo98Unhandled(0x23)) { Neo98CtrlCEnd(); return true; }
	neo98_ctrl_c.ss = SegValue(ss);
	neo98_ctrl_c.sp = reg_sp;
	for (unsigned i = 0; i < 3; ++i) neo98_ctrl_c.frame[i] = real_readw(SegValue(ss), reg_sp + i * 2);
	neo98_ctrl_c.open = true;
	SETFLAGBIT(CF, false);
	CPU_SW_Interrupt(0x23, reg_eip - 4); // back to the callback of INT 21h
	return true;
}
// A handle of the console that reads and writes lines (not raw): a 3 of a
// file is no Ctrl+C.
bool DBP_Neo98ConsoleHandle(Bit16u handle)
{
	const Bit8u at = RealHandle(handle);
	if (at >= DOS_FILES || !Files[at]) return false;
	const Bit16u info = Files[at]->GetInformation();
	return (info & 0x80) && (info & 3) && !(info & 0x20);
}
// A Windows program ended by Ctrl+C: the DOS program that waited for it gets
// the Ctrl+C too, at a call of its own after it has asked how the program
// ended (4Dh), whatever call that is, as with BREAK on. COMMAND.COM then asks
// whether its batch file ends: a loop of such programs with ECHO OFF makes
// none of the calls that look for the key. Its resident part, whose code lies
// in the segment of the PSP, still takes the end for one of a program.
static Bit8u neo98_ctrl_c_once; // 1: before 4Dh, 2: after it
void DBP_Neo98CtrlCOnce() { neo98_ctrl_c_once = 1; }
static bool Neo98CtrlCOnce()
{
	if (reg_ah == 0x4d && neo98_ctrl_c_once) neo98_ctrl_c_once = 2;
	else if (neo98_ctrl_c_once == 2 && real_readw(SegValue(ss), reg_sp + 2) != dos.psp()) { neo98_ctrl_c_once = 0; return true; }
	return false;
}
// The calls that look for Ctrl+C before they do anything: input and output of
// characters, but not the raw ones 06h and 07h, and lines of the console; all
// calls with BREAK on.
static bool Neo98CtrlCWaits()
{
	switch (reg_ah)
	{
	case 0x00: case 0x06: case 0x07: case 0x4c: case 0x50: case 0x51: case 0x62: return false;
	}
	if (Neo98CtrlCOnce()) return true;
	switch (reg_ah)
	{
	case 0x01: case 0x02: case 0x08: case 0x09: case 0x0a: case 0x0b: break;
	case 0x3f: case 0x40: if (DBP_Neo98ConsoleHandle(reg_bx)) break; // fallthrough
	default: if (!dos.breakcheck) return false;
	}
	const Bit16u head = mem_readw(BIOS_KEYBOARD_BUFFER_HEAD);
	if (head == mem_readw(BIOS_KEYBOARD_BUFFER_TAIL) || real_readb(0x40, head) != 3) return false;
	const Bit16u next = head + 2;
	mem_writew(BIOS_KEYBOARD_BUFFER_HEAD, next >= mem_readw(BIOS_KEYBOARD_BUFFER_END) ? mem_readw(BIOS_KEYBOARD_BUFFER_START) : next);
	return true;
}
// The country calls of INT 21h with the tables COUNTRY= of CONFIG.SYS names;
// DOSBox's DOS knows country 001 alone.
static bool Neo98Country()
{
	const Neo98DbpState& s = *DBP_Neo98State();
	auto info = [&](unsigned at) -> Bit8u { return at >= 0x16 && at < 0x1a ? dos.tables.country[at - 4] : s.country_info[at]; }; // DOSBox's case map routine
	auto capital = [&](Bit8u c) -> Bit8u { return c >= 'a' && c <= 'z' ? (Bit8u)(c - 32) : c >= 0x80 ? s.country_upper[c - 0x80] : c; };
	if (reg_ah == 0x38)
	{
		const unsigned wanted = reg_al == 0xff ? reg_bx : reg_al;
		if (wanted && wanted != s.country)
		{
			reg_ax = DOSERR_FILE_NOT_FOUND;
			CALLBACK_SCF(true);
			return true;
		}
		if (reg_dx != 0xffff)
			for (unsigned i = 0; i < 0x18; ++i) mem_writeb(SegPhys(ds) + reg_dx + i, info(4 + i));
		reg_ax = reg_bx = (Bit16u)s.country;
		CALLBACK_SCF(false);
		return true;
	}
	if (reg_ah != 0x65) return false;
	const PhysPt out = SegPhys(es) + reg_di;
	const Bit16u page = dos.loaded_codepage ? dos.loaded_codepage : 437;
	switch (reg_al & 0x7f)
	{
	case 0x01:
	{
		if (reg_al != 0x01 || reg_cx < 5) return false;
		const Bit16u bytes = reg_cx < 3 + 0x26 ? reg_cx : (Bit16u)(3 + 0x26);
		mem_writeb(out, 1);
		mem_writew(out + 1, (Bit16u)(bytes - 3));
		for (unsigned i = 0; i + 3 < bytes; ++i) mem_writeb(out + 3 + i, info(i));
		reg_cx = bytes;
		break;
	}
	case 0x02: case 0x04: case 0x06: // the tables, whose places DOSBox's answer names
		for (unsigned i = 0; i < 128; ++i) mem_writeb(Real2Phys(dos.tables.upcase) + 2 + i, s.country_upper[i]);
		for (unsigned i = 0; i < 256; ++i) mem_writeb(Real2Phys(dos.tables.collatingseq) + 2 + i, s.country_order[i]);
		return false;
	case 0x20:
		reg_dl = capital(reg_dl);
		reg_ax = (Bit16u)(0x6500 | reg_dl);
		CALLBACK_SCF(false);
		return true;
	case 0x21: case 0x22: // CX characters, or up to a zero
		for (unsigned i = 0; i < ((reg_al & 0x7f) == 0x21 ? (unsigned)reg_cx : 0x10000u); ++i)
		{
			const PhysPt at = SegPhys(ds) + (Bit16u)(reg_dx + i);
			const Bit8u c = mem_readb(at);
			if (!c && (reg_al & 0x7f) == 0x22) break;
			mem_writeb(at, capital(c));
		}
		break;
	default: return false;
	}
	reg_ax = page;
	CALLBACK_SCF(false);
	return true;
}
bool DBP_Neo98Dos21()
{
	neo98_after_ax = 0;
	if (!DBP_Neo98Active()) return false;
	if (neo98_ctrl_c.open && Neo98CtrlCFrame() && (reg_sp == neo98_ctrl_c.sp || (Bit16u)(reg_sp + 2) == neo98_ctrl_c.sp))
	{
		// INT 23h came back.
		neo98_ctrl_c.open = false;
		reg_sp = neo98_ctrl_c.sp;
		if (reg_flags & FLAG_CF) { Neo98CtrlCEnd(); return true; }
	}
	if (Neo98CtrlCWaits() && DBP_Neo98CtrlC()) return true;
	if (DBP_Neo98State()->country && Neo98Country()) return true;
	switch (reg_ah)
	{
	case 0x65:
		switch (reg_al)
		{
		case 0x01: case 0x02: case 0x04: case 0x05: case 0x06: case 0x07:
		case 0x20:
			// AX then holds the code page (437), after 6520h AL the
			// character in capitals (6541h for 'a').
			neo98_after_ax = reg_ax;
			return false;
		case 0x21: case 0x22:
			return false;
		case 0x23: // yes or no: 1 yes, 0 no, 2 neither (DOSBox's DOS stopped the machine)
		{
			const Bit8u c = (Bit8u)(reg_dl & 0xdf);
			reg_ax = c == 'Y' ? 1 : c == 'N' ? 0 : 2;
			CALLBACK_SCF(false);
			return true;
		}
		case 0xa0: case 0xa1: case 0xa2: // file names in capitals: as 20h-22h
			reg_al = (Bit8u)(reg_al - 0x80);
			return false;
		default: // 03h and unknown subfunctions fail (DOSBox's DOS stopped the machine for these)
			reg_ax = DOSERR_FUNCTION_NUMBER_INVALID;
			CALLBACK_SCF(true);
			return true;
		}
	case 0x5e:
		if (reg_al != 0) return false;
		// The machine's name: none (CH 0), the buffer 15 spaces and a zero.
		for (unsigned i = 0; i < 15; ++i) mem_writeb(SegPhys(ds) + reg_dx + i, ' ');
		mem_writeb(SegPhys(ds) + reg_dx + 15, 0);
		reg_ax = 0;
		reg_cx = 0;
		CALLBACK_SCF(false);
		return true;
	case 0x44:
	{
		Bit8u drive;
		if (reg_al == 0x09 && Neo98DosDrive(reg_bl, drive))
		{
			// Whether the drive is remote: a local one, DX 0840h, AX 0.
			reg_ax = 0;
			reg_dx = 0x0840;
			CALLBACK_SCF(false);
			return true;
		}
		if (reg_al != 0x0d || (reg_ch != 0x08 && reg_ch != 0x48) || (reg_cl != 0x60 && reg_cl != 0x66)) return false;
		if (!Neo98DosDrive(reg_bl, drive)) return false;
		const PhysPt at = SegPhys(ds) + reg_dx;
		if (reg_cl == 0x66)
		{
			// The media ID: the volume's serial number and label, "FAT32";
			// AX stays 440Dh.
			const Neo98DbpDrive* volume = Neo98DosVolume(drive);
			char label[12] = "NO NAME    ";
			if (volume && volume->label[0])
				for (unsigned i = 0; i < 11; ++i) label[i] = i < strlen(volume->label) ? volume->label[i] : ' ';
			mem_writed(at + 2, volume ? volume->serial : 0);
			for (unsigned i = 0; i < 11; ++i) mem_writeb(at + 6 + i, (Bit8u)label[i]);
			static const char fs[] = "FAT32   ";
			for (unsigned i = 0; i < 8; ++i) mem_writeb(at + 0x11 + i, (Bit8u)fs[i]);
			CALLBACK_SCF(false);
			return true;
		}
		Neo98DosParameters(at, drive, reg_ch == 0x48);
		reg_ax = 0;
		CALLBACK_SCF(false);
		return true;
	}
	case 0x73:
	{
		if (reg_al != 0x03) return false;
		// The free space of FAT32 (7303h): DS:DX the root, ES:DI the block.
		char root[4] = {};
		for (unsigned i = 0; i < 3; ++i) root[i] = (char)mem_readb(SegPhys(ds) + reg_dx + i);
		Bit8u drive = DOS_GetDefaultDrive();
		if (root[0] && root[1] == ':') drive = (Bit8u)((root[0] & 0xdf) - 'A');
		if (drive >= DOS_DRIVES || !Drives[drive] || !Neo98DosDrive((Bit8u)(drive + 1), drive)) return false;
		const PhysPt at = SegPhys(es) + reg_di;
		if (reg_cx < 0x2c) { reg_ax = DOSERR_FUNCTION_NUMBER_INVALID; CALLBACK_SCF(true); return true; }
		const Neo98Geometry g = Neo98DosGeometry(drive);
		mem_writew(at, 0x2c);
		mem_writew(at + 2, 0);
		mem_writed(at + 4, 8);
		mem_writed(at + 8, 512);
		mem_writed(at + 12, g.free_clusters);
		mem_writed(at + 16, g.clusters);
		mem_writed(at + 20, g.free_clusters * 8);
		mem_writed(at + 24, g.clusters * 8);
		mem_writed(at + 28, g.free_clusters);
		mem_writed(at + 32, g.clusters);
		mem_writed(at + 36, 0);
		mem_writed(at + 40, 0);
		CALLBACK_SCF(false); // AX stays 7303h
		return true;
	}
	default:
		return false;
	}
}
void DBP_Neo98Dos21After()
{
	const Bit16u call = neo98_after_ax;
	neo98_after_ax = 0;
	// The carry of the call is in the flags of its frame (CALLBACK_SCF).
	if (!call || (real_readw(SegValue(ss), reg_sp + 4) & FLAG_CF)) return;
	if (call == 0x6520) reg_ax = (Bit16u)(0x6500 | reg_dl);
	else reg_ax = dos.loaded_codepage ? dos.loaded_codepage : 437;
}
// INT 21h AH=71h; false leaves the call to DOS (no long names).
bool DBP_Neo98Lfn()
{
	if (!DBP_Neo98Active()) return false;
	const PhysPt ds_dx = SegPhys(ds) + reg_dx, ds_si = SegPhys(ds) + reg_si, es_di = SegPhys(es) + reg_di;
	switch (reg_al)
	{
	case 0x0d: // reset the drive
		LfnDone();
		return true;
	case 0x39: case 0x3a: case 0x3b: // make, remove, change a directory
	{
		LfnPath p;
		if (!LfnResolve(LfnString(ds_dx).c_str(), p, reg_al == 0x39)) { LfnFailDos(); return true; }
		if (reg_al == 0x39)
		{
			if (p.exists) { LfnFail(DOSERR_ACCESS_DENIED); return true; }
			bool made;
			if (p.nd) { std::vector<char> path(p.longp.begin(), p.longp.end()); path.push_back(0); made = p.nd->MakeDir(&path[0]); }
			else if (LfnListed(p.drive)) { std::vector<char> path = LfnNewPath(p); made = Drives[p.drive]->MakeDir(&path[0]); if (!made) DOS_SetError(DOSERR_ACCESS_DENIED); }
			else made = DOS_MakeDir(LfnDos(p).c_str());
			if (!made) { LfnFailDos(); return true; }
		}
		else if (LfnKept(p) && !p.shortp.empty() && !(p.entry.attributes & DOS_ATTR_DIRECTORY)) { LfnFail(DOSERR_PATH_NOT_FOUND); return true; }
		else if (!(reg_al == 0x3a ? DOS_RemoveDir(LfnDos(p).c_str()) : DOS_ChangeDir(LfnDos(p).c_str()))) { LfnFailDos(); return true; }
		// As Windows 98 left AX: 3900h, 3A00h, and 0 after a change of directory.
		reg_ax = reg_al == 0x3b ? 0 : (Bit16u)(reg_al << 8);
		LfnDone();
		return true;
	}
	case 0x41: // delete, with wildcards when SI is 1
	{
		if (reg_si != 1)
		{
			LfnPath p;
			if (!LfnResolve(LfnString(ds_dx).c_str(), p, false) || !DOS_UnlinkFile(LfnDos(p).c_str())) { LfnFailDos(); return true; }
			reg_ax = 0x4100;
			LfnDone();
			return true;
		}
		LfnPath dir; std::string pattern;
		if (!LfnSplitPattern(LfnString(ds_dx).c_str(), dir, pattern)) { LfnFailDos(); return true; }
		std::vector<Neo98DbpEntry> list;
		LfnList(dir, list);
		unsigned deleted = 0;
		Bit16u error = DOSERR_FILE_NOT_FOUND;
		for (size_t i = 0; i < list.size(); ++i)
		{
			const Neo98DbpEntry& e = list[i];
			const Bit8u attr = (Bit8u)e.attributes;
			if (attr & DOS_ATTR_DIRECTORY) continue;
			if (attr & ~reg_cl & (DOS_ATTR_HIDDEN | DOS_ATTR_SYSTEM)) continue;
			if ((attr & reg_ch) != reg_ch) continue;
			if (!LfnMatch(pattern.c_str(), LfnLongOf(e).c_str()) && !LfnMatch(pattern.c_str(), e.name)) continue;
			if (DOS_UnlinkFile((std::string(1, (char)('A' + dir.drive)) + ":\\" + LfnJoin(dir.shortp, e.name)).c_str())) ++deleted;
			// A match on a read-only CD is access denied, not a failed search.
			else if (dos.errorcode) error = dos.errorcode;
		}
		if (!deleted) { LfnFail(error); return true; }
		LfnDone();
		return true;
	}
	case 0x43: // attributes and times
	{
		LfnPath p;
		if (!LfnResolve(LfnString(ds_dx).c_str(), p, false)) { LfnFailDos(); return true; }
		Bit16u attr = 0;
		if (LfnKept(p) && p.shortp.empty()) attr = DOS_ATTR_DIRECTORY;
		else if (LfnKept(p)) attr = (Bit16u)p.entry.attributes;
		else if (!DOS_GetFileAttr(LfnDos(p).c_str(), &attr)) { LfnFailDos(); return true; }
		switch (reg_bl)
		{
		case 0: reg_cx = reg_ax = attr; break;
		case 1: break; // as DOSBox's 4301h: the attributes stay
		case 2: reg_ax = (Bit16u)p.entry.size; reg_dx = (Bit16u)(p.entry.size >> 16); break;
		case 3: case 5: case 7: // a time set
			if (p.nd && reg_bl == 3 && p.nd->files.set_time(p.nd->files.owner, p.shortp.c_str(), reg_di, reg_cx)) { LfnFail(DOSERR_ACCESS_DENIED); return true; }
			break;
		case 4: reg_cx = (Bit16u)p.entry.time; reg_di = (Bit16u)p.entry.date; break;
		case 6: reg_di = (Bit16u)p.entry.date; break;
		case 8: reg_cx = (Bit16u)p.entry.time; reg_di = (Bit16u)p.entry.date; reg_si = 0; break;
		default: LfnFail(DOSERR_FUNCTION_NUMBER_INVALID); return true;
		}
		LfnDone();
		return true;
	}
	case 0x47: // the current directory, long
	{
		const Bit8u drive = reg_dl ? (Bit8u)(reg_dl - 1) : DOS_GetDefaultDrive();
		if (drive >= DOS_DRIVES || !Drives[drive]) { LfnFail(DOSERR_INVALID_DRIVE); return true; }
		LfnPath p;
		std::string here = std::string(1, (char)('A' + drive)) + ":\\" + Drives[drive]->curdir;
		if (!LfnResolve(here.c_str(), p, false)) p.longp = Drives[drive]->curdir;
		LfnPut(ds_si, p.longp, 261);
		reg_ax = 0;
		LfnDone();
		return true;
	}
	case 0x4e: case 0x4f: case 0xa1: // find first, next, the end of a search
	{
		if (reg_al == 0x4e)
		{
			LfnPath dir; std::string pattern;
			if (!LfnSplitPattern(LfnString(ds_dx).c_str(), dir, pattern)) { LfnFail(DOSERR_PATH_NOT_FOUND); return true; }
			unsigned slot = 0;
			while (slot < LfnSearchCount && lfn_searches[slot].used) ++slot;
			if (slot == LfnSearchCount) { LfnFail(DOSERR_TOO_MANY_OPEN_FILES); return true; }
			LfnSearch& s = lfn_searches[slot];
			s.entries.clear();
			s.index = 0;
			s.allowed = reg_cl; s.required = reg_ch; s.date_format = (Bit8u)reg_si;
			std::vector<Neo98DbpEntry> list;
			LfnList(dir, list);
			for (size_t i = 0; i < list.size(); ++i)
				if (LfnMatch(pattern.c_str(), LfnLongOf(list[i]).c_str()) || LfnMatch(pattern.c_str(), list[i].name)) s.entries.push_back(list[i]);
			// A device is in every directory there is: COPY CON, and
			// IF EXIST C:\GAMES\NUL, which asks whether the directory is there.
			const Bit8u device = DOS_FindDevice(pattern.c_str());
			if (device != DOS_DEVICES && s.entries.empty())
			{
				Neo98DbpEntry e;
				safe_strncpy(e.name, Devices[device]->name, sizeof e.name);
				e.attributes = DOS_ATTR_DEVICE;
				s.entries.push_back(e);
			}
			if (!LfnNext(s, es_di)) { s.entries.clear(); LfnFail(DOSERR_NO_MORE_FILES); return true; }
			s.used = 1;
			s.handle = lfn_next_handle;
			lfn_next_handle = (Bit16u)(lfn_next_handle == 0xfffe ? LfnFirstHandle : lfn_next_handle + 1);
			reg_ax = s.handle;
			reg_cx = 0;
			LfnDone();
			return true;
		}
		LfnSearch* found = LfnByHandle(reg_bx);
		if (!found) { LfnFail(DOSERR_INVALID_HANDLE); return true; }
		LfnSearch& s = *found;
		if (reg_al == 0xa1) { s.used = 0; s.entries.clear(); LfnDone(); return true; }
		s.date_format = (Bit8u)reg_si;
		if (!LfnNext(s, es_di)) { LfnFail(DOSERR_NO_MORE_FILES); return true; }
		reg_cx = 0;
		LfnDone();
		return true;
	}
	case 0x56: // rename
	{
		LfnPath from, to;
		if (!LfnResolve(LfnString(ds_dx).c_str(), from, false)) { LfnFailDos(); return true; }
		if (!LfnResolve(LfnString(es_di).c_str(), to, true)) { LfnFailDos(); return true; }
		if (to.exists) { LfnFail(DOSERR_ACCESS_DENIED); return true; }
		if (from.drive != to.drive) { LfnFail(DOSERR_NOT_SAME_DEVICE); return true; }
		bool renamed;
		if (from.nd)
		{
			std::vector<char> a(from.longp.begin(), from.longp.end()), b(to.longp.begin(), to.longp.end());
			a.push_back(0); b.push_back(0);
			renamed = from.nd->Rename(&a[0], &b[0]);
		}
		else if (LfnListed(from.drive))
		{
			std::vector<char> a(from.shortp.begin(), from.shortp.end()), b = LfnNewPath(to);
			a.push_back(0);
			renamed = Drives[from.drive]->Rename(&a[0], &b[0]);
			if (!renamed) DOS_SetError(DOSERR_ACCESS_DENIED);
		}
		else renamed = DOS_Rename(LfnDos(from).c_str(), LfnDos(to).c_str());
		if (!renamed) { LfnFailDos(); return true; }
		reg_ax = 0x5600;
		LfnDone();
		return true;
	}
	case 0x60: // the true, short or long name
	{
		LfnPath p;
		const std::string given = LfnString(ds_si);
		if (!LfnResolve(given.c_str(), p, (reg_cl & 0xff) == 0)) { LfnFailDos(); return true; }
		const std::string root = std::string(1, (char)('A' + p.drive)) + ":\\";
		std::string result;
		switch (reg_cl)
		{
		case 0:
		{
			// The full name as given: the folders in capitals, the last
			// name as it was written ("C:\LONG FOLDER NAME\A Long File Name.text").
			std::string spelled = p.longp;
			const size_t cut = spelled.find_last_of('\\');
			const size_t end = cut == std::string::npos ? 0 : cut;
			for (size_t i = 0; i < end; ++i) if (spelled[i] >= 'a' && spelled[i] <= 'z') spelled[i] = (char)(spelled[i] - 32);
			if (cut != std::string::npos || !p.last.empty()) spelled = spelled.substr(0, cut == std::string::npos ? 0 : cut + 1) + p.last;
			result = root + spelled;
			break;
		}
		case 1: result = root + p.shortp; break;
		case 2: result = root + p.longp; break;
		default: LfnFail(DOSERR_FUNCTION_NUMBER_INVALID); return true;
		}
		LfnPut(es_di, result, 261);
		reg_ax = 0x6000;
		LfnDone();
		return true;
	}
	case 0x6c: case 0xa9: // open or create
	{
		LfnPath p;
		const std::string wanted = LfnString(ds_si);
		const Bit8u mode = (Bit8u)(reg_bx & 0xff);
		const Bit16u action = reg_dx, attributes = reg_cx;
		Bit16u handle = 0, taken = 0;
		if (DOS_FindDevice(wanted.c_str()) != DOS_DEVICES)
		{
			// CON, PRN, NUL: opened, never made (COPY CON, COPY to PRN).
			if (!DOS_OpenFile(wanted.c_str(), mode, &handle)) { LfnFailDos(); return true; }
			reg_ax = handle;
			reg_cx = 1;
			LfnDone();
			return true;
		}
		if (!LfnResolve(wanted.c_str(), p, true)) { LfnFailDos(); return true; }
		if (p.exists && !p.shortp.empty())
		{
			if (p.entry.attributes & DOS_ATTR_DIRECTORY) { LfnFail(DOSERR_ACCESS_DENIED); return true; }
			if ((action & 3) == 0) { LfnFail(DOSERR_FILE_ALREADY_EXISTS); return true; }
			if ((action & 3) == 2)
			{
				if (!DOS_CreateFile(LfnDos(p).c_str(), attributes & 0x27, &handle)) { LfnFailDos(); return true; }
				taken = 3;
			}
			else
			{
				if (!DOS_OpenFile(LfnDos(p).c_str(), mode, &handle)) { LfnFailDos(); return true; }
				taken = 1;
			}
		}
		else
		{
			if (!(action & 0x10)) { LfnFail(DOSERR_FILE_NOT_FOUND); return true; }
			if (p.nd)
			{
				if (unsigned e = p.nd->files.create(p.nd->files.owner, p.longp.c_str(), (attributes & 0x27) | DOS_ATTR_ARCHIVE, false))
				{
					LfnFail(Neo98DosError(e));
					return true;
				}
				LfnPath made;
				if (!LfnResolve((std::string(1, (char)('A' + p.drive)) + ":\\" + p.longp).c_str(), made, false) ||
				    !DOS_OpenFile(LfnDos(made).c_str(), mode, &handle)) { LfnFailDos(); return true; }
			}
			else if (LfnListed(p.drive))
			{
				// Made under its long name, then opened by the 8.3 name
				// the drive gave it.
				std::vector<char> path = LfnNewPath(p);
				DOS_File* made_file = NULL;
				if (!Drives[p.drive]->FileCreate(&made_file, &path[0], (Bit16u)((attributes & 0x27) | DOS_ATTR_ARCHIVE)) || !made_file)
				{
					LfnFail(DOSERR_ACCESS_DENIED);
					return true;
				}
				// Closed as DOS closes its last handle: with one reference. A
				// file of the drive below an overlay (Union_WriteHandle) lets
				// its own file go at that count only, and stayed open, with
				// its file of the host, from Windows' COMMAND.COM's every
				// redirection into a new file.
				made_file->AddRef();
				made_file->Close();
				made_file->RemoveRef();
				delete made_file;
				LfnPath made;
				if (!LfnResolve((std::string(1, (char)('A' + p.drive)) + ":\\" + p.longp).c_str(), made, false) ||
				    !DOS_OpenFile(LfnDos(made).c_str(), mode, &handle)) { LfnFailDos(); return true; }
			}
			else if (!DOS_CreateFile(LfnDos(p).c_str(), attributes & 0x27, &handle)) { LfnFailDos(); return true; }
			taken = 2;
		}
		reg_ax = handle;
		reg_cx = taken;
		LfnDone();
		return true;
	}
	case 0xa0: // the volume's information
	{
		const Bit16u size = reg_cx;
		static const char fs[] = "FAT32";
		for (unsigned i = 0; i < sizeof fs && i < size; ++i) mem_writeb(es_di + i, (Bit8u)fs[i]);
		reg_ax = 0x0200; // as Windows 98 left it, in real and protected mode
		reg_bx = 0x4006; // case kept, Unicode on the disk, long names
		reg_cx = 255;
		reg_dx = 260;
		LfnDone();
		return true;
	}
	case 0xa6: // the information of an open file
	{
		const Bit8u handle = RealHandle(reg_bx);
		if (handle >= DOS_FILES || !Files[handle] || !Files[handle]->IsOpen()) { LfnFail(DOSERR_INVALID_HANDLE); return true; }
		DOS_File* f = Files[handle];
		f->UpdateDateTimeFromHost();
		Bit32u here = 0, end = 0;
		f->Seek(&here, DOS_SEEK_CUR);
		f->Seek(&end, DOS_SEEK_END);
		f->Seek(&here, DOS_SEEK_SET);
		for (unsigned i = 0; i < 0x34; ++i) mem_writeb(ds_dx + i, 0);
		mem_writed(ds_dx, f->attr ? f->attr : DOS_ATTR_ARCHIVE);
		const Bit64u ft = LfnFileTime(f->date, f->time);
		for (unsigned t = 0; t < 3; ++t) { mem_writed(ds_dx + 4 + t * 8, (Bit32u)ft); mem_writed(ds_dx + 8 + t * 8, (Bit32u)(ft >> 32)); }
		mem_writed(ds_dx + 0x1c, 0x1234);
		mem_writed(ds_dx + 0x24, end);
		mem_writed(ds_dx + 0x28, 1);
		mem_writed(ds_dx + 0x30, handle + 1u);
		LfnDone();
		return true;
	}
	case 0xa7: // file time and DOS time
		if (reg_bl == 0)
		{
			const Bit64u ft = (Bit64u)mem_readd(ds_si) | ((Bit64u)mem_readd(ds_si + 4) << 32);
			Bit16u date, time; Bit8u centis;
			LfnDosTime(ft, date, time, centis);
			reg_cx = time; reg_dx = date; reg_bh = centis;
			LfnDone();
			return true;
		}
		if (reg_bl == 1)
		{
			const Bit64u ft = LfnFileTime(reg_dx, reg_cx, reg_bh);
			mem_writed(es_di, (Bit32u)ft);
			mem_writed(es_di + 4, (Bit32u)(ft >> 32));
			LfnDone();
			return true;
		}
		LfnFail(DOSERR_FUNCTION_NUMBER_INVALID);
		return true;
	default:
		return false;
	}
}

// NEO98: what a saved state holds of the drives the host keeps. The files are the host's, and the state has a copy of
// them of its own; open files come back through DBPSerialize_Files, which
// opens them again by name and puts them at their place. What is left are the
// searches: a program between FindFirst and FindNext holds the number of its
// search in its DTA, and the names that search took live here.
#include <dbp_serialize.h>
// The DPMI host of the machine (neo98_dpmi.inc) is part of the state too.
void DBP_Neo98DpmiSerialize(DBPArchive &ar);
void DBPSerialize_Neo98(DBPArchive& ar)
{
	if (ar.mode == DBPArchive::MODE_ZERO) return;
	if (ar.mode == DBPArchive::MODE_MAXSIZE) { ar.SerializeBytes(NULL, 1 << 20); return; }
	for (Bit8u letter = 0; letter != DOS_DRIVES; letter++)
	{
		neo98Drive* drive = (Drives[letter] ? dynamic_cast<neo98Drive*>(Drives[letter]) : NULL);
		Bit16u count = 0, next = (drive ? drive->next_search : (Bit16u)0);
		if (drive && ar.mode != DBPArchive::MODE_LOAD)
			for (unsigned i = 0; i != neo98Drive::SearchSlots; i++)
				if (drive->searches[i].active) count++;
		ar << count << next;
		if (drive && ar.mode == DBPArchive::MODE_LOAD)
		{
			for (unsigned i = 0; i != neo98Drive::SearchSlots; i++) { drive->searches[i].active = false; drive->searches[i].entries.clear(); }
			drive->next_search = (Bit16u)(next % neo98Drive::SearchSlots);
		}
		for (Bit16u id = (Bit16u)-1; count--;)
		{
			Bit32u index = 0, date = 0, time = 0, entries = 0; Bit8u root = 0;
			if (ar.mode != DBPArchive::MODE_LOAD)
			{
				while (!drive->searches[++id].active) { }
				const neo98Drive::Search& s = drive->searches[id];
				index = (Bit32u)s.index; date = s.date; time = s.time; root = (s.root ? 1 : 0); entries = (Bit32u)s.entries.size();
			}
			ar << id << index << date << time << root << entries;
			if (ar.mode == DBPArchive::MODE_LOAD)
			{
				if (entries > 0x100000) { ar.had_error = DBPArchive::ERR_LAYOUT; return; }
				if (!drive || id >= neo98Drive::SearchSlots)
				{
					ar.Discard(entries * sizeof(Neo98DbpEntry));
					ar.warnings |= DBPArchive::WARN_WRONGDRIVES;
					continue;
				}
				neo98Drive::Search& s = drive->searches[id];
				s.index = index; s.date = date; s.time = time; s.root = (root != 0); s.active = true;
				s.entries.resize(entries);
				if (entries) ar.SerializeBytes(&s.entries[0], entries * sizeof(Neo98DbpEntry));
			}
			else if (entries) ar.SerializeBytes(&drive->searches[id].entries[0], entries * sizeof(Neo98DbpEntry));
			if (ar.had_error) return;
		}
	}
	// The searches by long name (714Eh) and the number of the next one.
	Bit16u next = lfn_next_handle, used = 0;
	if (ar.mode != DBPArchive::MODE_LOAD)
		for (unsigned i = 0; i != LfnSearchCount; i++) used += lfn_searches[i].used ? 1 : 0;
	ar << next << used;
	if (ar.mode == DBPArchive::MODE_LOAD)
	{
		if (used > LfnSearchCount) { ar.had_error = DBPArchive::ERR_LAYOUT; return; }
		lfn_next_handle = next;
		for (unsigned i = 0; i != LfnSearchCount; i++) { lfn_searches[i].used = 0; lfn_searches[i].entries.clear(); }
	}
	for (unsigned i = 0, k = 0; k != used; i++)
	{
		LfnSearch& s = lfn_searches[ar.mode == DBPArchive::MODE_LOAD ? k : i];
		if (ar.mode != DBPArchive::MODE_LOAD && !s.used) continue;
		k++;
		Bit32u index = (Bit32u)s.index, entries = (Bit32u)s.entries.size();
		ar << s.handle << s.allowed << s.required << s.date_format << index << entries;
		if (ar.mode == DBPArchive::MODE_LOAD)
		{
			if (entries > 0x100000 || index > entries) { ar.had_error = DBPArchive::ERR_LAYOUT; return; }
			s.used = 1;
			s.index = index;
			s.entries.resize(entries);
		}
		if (entries) ar.SerializeBytes(&s.entries[0], entries * sizeof(Neo98DbpEntry));
		if (ar.had_error) return;
	}
	DBP_Neo98DpmiSerialize(ar);
}
