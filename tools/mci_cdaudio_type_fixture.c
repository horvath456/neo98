// SPDX-License-Identifier: GPL-2.0-or-later
// The CD player opened by the number of its type, MCI_OPEN_TYPE_ID
// (tools/test_mci_cdaudio_type_host.py). Writes one line per step into
// C:\MCICD.TXT: the step, the answer of mciSendCommandA and a value.
typedef unsigned U;
#define API __declspec(dllimport) __stdcall
API U mciSendCommandA(U, U, U, void *);
API U CreateFileA(const char *, U, U, void *, U, U, U);
API U WriteFile(U, const void *, U, U *, void *);
API U CloseHandle(U);
API void Sleep(U);
API void ExitProcess(U);

static U file;
static void line(const char *step, U answer, U value)
{
    char text[64];
    const U numbers[2] = {answer, value};
    U n = 0, i, done;
    while (*step)
        text[n++] = *step++;
    for (i = 0; i < 2; ++i)
    {
        char digits[12];
        U count = 0, v = numbers[i];
        do
            digits[count++] = (char)('0' + v % 10);
        while (v /= 10);
        text[n++] = ' ';
        while (count)
            text[n++] = digits[--count];
    }
    text[n++] = '\r';
    text[n++] = '\n';
    WriteFile(file, text, n, &done, 0);
}
void mainCRTStartup(void)
{
    static U open[5], status[4], set[3], play[3];
    U device, answer;
    file = CreateFileA("C:\\MCICD.TXT", 0x40000000, 0, 0, 2, 0, 0);
    open[2] = 600; // no such type
    line("unknown", mciSendCommandA(0, 0x803, 0x3000, open), 0);
    open[2] = 516;                                      // MCI_DEVTYPE_CD_AUDIO
    answer = mciSendCommandA(0, 0x803, 0x3000, open);   // MCI_OPEN_TYPE | MCI_OPEN_TYPE_ID
    device = open[1];
    line("open", answer, 0);
    if (!answer)
    {
        status[2] = 3; // MCI_STATUS_NUMBER_OF_TRACKS
        answer = mciSendCommandA(device, 0x814, 0x100, status);
        line("tracks", answer, status[1]);
        set[1] = 10; // MCI_FORMAT_TMSF
        line("format", mciSendCommandA(device, 0x80d, 0x400, set), 0);
        play[1] = 2; // from track 2
        line("play", mciSendCommandA(device, 0x806, 4, play), 0);
        Sleep(700);
        status[2] = 4; // MCI_STATUS_MODE
        answer = mciSendCommandA(device, 0x814, 0x100, status);
        line("mode", answer, status[1]);
        line("close", mciSendCommandA(device, 0x804, 0, 0), 0);
    }
    CloseHandle(file);
    ExitProcess(0);
}
