// SPDX-License-Identifier: GPL-2.0-or-later
// The setup assistant and the settings window of the Mac app; see
// tools/host_setup.h and docs/BUILDING.md.
#include "host_setup.h"
#include "host_game_machine.h"
#include "host_product_key.h"
#include "host_text_mac.h"
#import <AppKit/AppKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include <dirent.h>
#include <string>
#include <vector>

using HostText::Tr;

namespace
{
#ifdef __x86_64__
constexpr bool IntelMac = true; // Unicorn runs Windows' own Setup engine there
#else
constexpr bool IntelMac = false;
#endif
NSString *Text(const std::string &text) { return [NSString stringWithUTF8String:text.c_str()] ?: @""; }
std::string Utf8(NSString *text) { return text ? std::string(text.UTF8String) : std::string(); }
void Say(const std::string &line)
{
    printf("NEO98 WIZARD %s\n", line.c_str());
    fflush(stdout);
}
bool Headless()
{
    const char *driver = getenv("SDL_VIDEODRIVER");
    return driver && !strcmp(driver, "dummy");
}
const char *const Tools[] = {"qemu-system-i386", "mformat", "mcopy", "mdel", "mmd", "mdir", "cabextract", "tesseract"};
const char *const BrewLine = "brew install qemu mtools cabextract tesseract";
// The setup toolkit of a release (tools/setup_toolkit.py): QEMU, mtools,
// cabextract, tesseract and Python inside the bundle, so setup needs nothing
// installed. Empty in a checkout without build/setup-toolkit.
std::string Toolkit()
{
    const std::string contents = HostSettings::BundleContents();
    const std::string bundled = contents.empty() ? "" : contents + "/Resources/toolkit";
    if (!bundled.empty() && !access((bundled + "/bin/qemu-system-i386").c_str(), X_OK))
        return bundled;
    const std::string checkout = HostSettings::Parent(HostSettings::Parent(HostSettings::Parent(
                                     HostSettings::Executable()))) + "/build/setup-toolkit";
    if (contents.empty() && !access((checkout + "/bin/qemu-system-i386").c_str(), X_OK))
        return checkout;
    return "";
}
std::string SetupPython()
{
    const std::string toolkit = Toolkit();
    return toolkit.empty() ? "/usr/bin/python3" : toolkit + "/python/bin/python3";
}
std::vector<std::string> ToolDirectories()
{
    const char *other = getenv("NEO98_SETUP_TOOL_DIRS");
    std::string text = other ? other : "/opt/homebrew/bin:/usr/local/bin";
    if (const std::string toolkit = Toolkit(); !toolkit.empty())
        text = toolkit + "/bin:" + text;
    std::vector<std::string> out;
    size_t at = 0;
    while (at <= text.size())
    {
        size_t end = text.find(':', at);
        if (end == std::string::npos)
            end = text.size();
        if (end > at)
            out.push_back(text.substr(at, end - at));
        at = end + 1;
    }
    return out;
}
std::vector<std::string> MissingTools()
{
    std::vector<std::string> missing;
    const auto directories = ToolDirectories();
    for (const char *tool : Tools)
    {
        bool found = false;
        for (const auto &directory : directories)
            if (!access((directory + "/" + tool).c_str(), X_OK))
                found = true;
        if (!found)
            missing.push_back(tool);
    }
    return missing;
}
// Where setup keeps the installed disk image until the copy is done.
std::string WorkDirectory() { return HostSettings::Directory() + "/setup"; }
// An installation that ran to its end and only waits for the copy: QEMU and
// the key are not needed again.
bool InstalledDiskWaiting()
{
    NSString *work = Text(WorkDirectory());
    for (NSString *name in [NSFileManager.defaultManager contentsOfDirectoryAtPath:work error:nil] ?: @[])
        if ([NSFileManager.defaultManager
                fileExistsAtPath:[[work stringByAppendingPathComponent:name] stringByAppendingPathComponent:@"state.json"]])
            return true;
    return false;
}
// tools/setup_win98.py: in the bundle under Resources/setup, in a checkout
// three folders above build/native-app/neo98-host.
std::string SetupScript(const char *name = "setup_win98.py")
{
    const std::string contents = HostSettings::BundleContents();
    if (!contents.empty())
        return contents + "/Resources/setup/tools/" + name;
    return HostSettings::Parent(HostSettings::Parent(HostSettings::Parent(HostSettings::Executable()))) +
           "/tools/" + name;
}
bool KeyLooksRight(NSString *key)
{
    unsigned count = 0;
    for (NSUInteger i = 0; i < key.length; ++i)
    {
        const unichar c = [key characterAtIndex:i];
        if (c == '-' || c == ' ')
            continue;
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')))
            return false;
        ++count;
    }
    return count == 25;
}
NSTextField *Label(NSView *view, NSString *text, NSRect frame, CGFloat size = 13, bool bold = false)
{
    NSTextField *label = [NSTextField wrappingLabelWithString:text];
    label.frame = frame;
    label.font = bold ? [NSFont boldSystemFontOfSize:size] : [NSFont systemFontOfSize:size];
    [view addSubview:label];
    return label;
}
NSTextField *Field(NSView *view, NSString *placeholder, NSRect frame)
{
    NSTextField *field = [[NSTextField alloc] initWithFrame:frame];
    field.placeholderString = placeholder;
    field.usesSingleLineMode = YES;
    field.cell.scrollable = YES;
    [view addSubview:field];
    return field;
}
NSButton *Button(NSView *view, NSString *title, id target, SEL action, NSRect frame)
{
    NSButton *button = [NSButton buttonWithTitle:title target:target action:action];
    button.frame = frame;
    [view addSubview:button];
    return button;
}
// Makes the bundle the program a double click on.exe,.com and.scr starts,
// as the "Open with" choice of the Finder does. The other document types of
// Info.plist have no other owner on a Mac. Not from a bare binary and not
// without a person, so a test never changes the Mac it runs on.
void ClaimFileTypes()
{
    NSURL *app = NSBundle.mainBundle.bundleURL;
    if (Headless() || ![app.pathExtension isEqualToString:@"app"] || !NSBundle.mainBundle.bundleIdentifier)
        return;
    LSRegisterURL((__bridge CFURLRef)app, true);
    for (NSString *extension in @[ @"exe", @"com", @"scr" ])
        if (UTType *type = [UTType typeWithFilenameExtension:extension])
            [NSWorkspace.sharedWorkspace setDefaultApplicationAtURL:app
                                                  toOpenContentType:type
                                                  completionHandler:^(NSError *error) {
                                                      Say("file type " + Utf8(extension) +
                                                          (error ? " refused: " + Utf8(error.localizedDescription)
                                                                 : " claimed"));
                                                  }];
}
// Whether a folder has something in it that a person would see there.
bool Occupied(const std::string &folder)
{
    bool taken = false;
    if (DIR *directory = opendir(folder.c_str()))
    {
        while (const dirent *entry = readdir(directory))
            if (entry->d_name[0] != '.')
                taken = true;
        closedir(directory);
    }
    return taken;
}
// ~/Neo98, or ~/Windows 98 where that name is taken by something else (on a
// Mac ~/Neo98 is also ~/neo98, which may be a checkout of this project).
std::string FreeDefaultMachine()
{
    const std::string folder = HostSettings::DefaultMachine();
    if (HostSettings::Ready(folder))
        return folder;
    return Occupied(folder) ? HostSettings::Home() + "/Windows 98" : folder;
}
// Whether the folder is a drive C: with Windows on it, whoever put it there:
// the files the import asks for (REQUIRED in tools/win98_import.py). A drive
// setup has finished has its marker as well (HostSettings::Ready).
bool HoldsWindows(const std::string &folder)
{
    for (const char *file : {"WINDOWS\\EXPLORER.EXE", "WINDOWS\\SYSTEM.DAT", "WINDOWS\\USER.DAT", "WINDOWS\\FONTS\\VGAFIX.FON"})
        if (HostGameMachine::HostFile(folder, file).empty())
            return false;
    return true;
}
// The drive C: a chosen folder means: the folder itself, or the only one of
// its subfolders that is one. Empty when there is none or more than one.
std::string WindowsIn(const std::string &folder)
{
    if (folder.empty() || HoldsWindows(folder))
        return folder;
    std::string found;
    if (DIR *directory = opendir(folder.c_str()))
    {
        while (const dirent *entry = readdir(directory))
        {
            const std::string inside = folder + "/" + entry->d_name;
            if (entry->d_name[0] == '.' || !HostSettings::IsDirectory(inside) || !HoldsWindows(inside))
                continue;
            if (!found.empty())
            {
                found.clear();
                break;
            }
            found = inside;
        }
        closedir(directory);
    }
    return found;
}
// The machine folder an imported drive goes to: the one of the form, else the
// first free one of the names a new machine gets. Never one inside the drive
// that is copied, and never one that has a drive C: already.
std::string ImportFolder(const std::string &source, const std::string &wanted)
{
    namespace fs = std::filesystem;
    std::error_code error;
    const std::string from = fs::weakly_canonical(source, error).string() + "/";
    const auto free = [&](const std::string &folder) {
        const std::string to = fs::weakly_canonical(folder, error).string() + "/";
        return to.compare(0, from.size(), from) && !HostSettings::Exists(folder + "/C") &&
               !HostSettings::Exists(folder + "/C.registry");
    };
    if (!wanted.empty() && wanted[0] == '/' && free(wanted))
        return wanted;
    const std::string usual = HostSettings::Home() + "/Windows 98";
    for (int number = 0; number < 100; ++number)
    {
        const std::string folder = number == 0   ? HostSettings::DefaultMachine()
                                   : number == 1 ? usual
                                                 : usual + " " + std::to_string(number);
        if (!Occupied(folder) && free(folder))
            return folder;
    }
    return std::string();
}
NSMenuItem *MenuItem(NSMenu *menu, NSString *title, SEL action, NSString *key)
{
    NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:Tr(title) action:action keyEquivalent:key];
    [menu addItem:item];
    return item;
}
// The menu bar while the assistant runs: quit, and the edit commands the text
// fields need for Cmd+V.
void AssistantMenu()
{
    NSMenu *bar = [[NSMenu alloc] initWithTitle:@"Neo98"];
    NSMenuItem *app = [[NSMenuItem alloc] initWithTitle:@"Neo98" action:nil keyEquivalent:@""];
    app.submenu = [[NSMenu alloc] initWithTitle:@"Neo98"];
    MenuItem(app.submenu, @"Quit Neo98", @selector(terminate:), @"q");
    [bar addItem:app];
    NSMenuItem *edit = [[NSMenuItem alloc] initWithTitle:Tr(@"Edit") action:nil keyEquivalent:@""];
    edit.submenu = [[NSMenu alloc] initWithTitle:Tr(@"Edit")];
    MenuItem(edit.submenu, @"Undo", @selector(undo:), @"z");
    MenuItem(edit.submenu, @"Redo", @selector(redo:), @"z").keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagShift;
    [edit.submenu addItem:NSMenuItem.separatorItem];
    MenuItem(edit.submenu, @"Cut", @selector(cut:), @"x");
    MenuItem(edit.submenu, @"Copy", @selector(copy:), @"c");
    MenuItem(edit.submenu, @"Paste", @selector(paste:), @"v");
    MenuItem(edit.submenu, @"Select All", @selector(selectAll:), @"a");
    [bar addItem:edit];
    [NSApp setMainMenu:bar];
}
} // namespace

// A file dropped anywhere on the assistant is the ISO, a folder an existing
// installation.
@interface NEO98DropView : NSView
@property(copy) void (^dropped)(NSString *path);
@end
@implementation NEO98DropView
- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender
{
    return NSDragOperationCopy;
}
- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender
{
    NSArray<NSURL *> *urls = [sender.draggingPasteboard readObjectsForClasses:@[ NSURL.class ]
                                                                    options:@{NSPasteboardURLReadingFileURLsOnlyKey : @YES}];
    if (!urls.count || !self.dropped)
        return NO;
    self.dropped(urls[0].path);
    return YES;
}
@end

@interface NEO98Assistant : NSObject <NSWindowDelegate, NSApplicationDelegate, NSTextFieldDelegate>
{
  @public
    NSWindow *window;
    NSTextField *isoField, *keyField, *folderField, *toolsLabel, *statusLabel, *messageLabel;
    NSTextField *titleLabel, *descriptionLabel, *percentLabel;
    NSMutableArray<NSView *> *formViews;
    NSButton *detailsButton;
    BOOL showingForm, showingDetails;
    NSButton *claimBox, *installButton, *existingButton, *recheckButton, *cancelButton, *isoButton, *folderButton;
    NSProgressIndicator *progress;
    NSImageView *previewView;
    NSTimer *previewTimer;
    NSString *previewDirectory, *previewPath;
    NSTextView *logView;
    NSScrollView *logScroll;
    NSTask *task;
    NSMutableData *partial;
    std::vector<std::string> steps;
    size_t nextStep;
    std::string cancelOn, machine;
    std::vector<std::string> opens;
    BOOL headless, success, cancelled, finished, importing;
    BOOL inMachine; // Setup runs in a QEMU machine, whose screen the progress page shows.
}
@end

@implementation NEO98Assistant
- (void)build:(const std::string &)folder
{
    const CGFloat w = 600, h = 500;
    window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, w, h)
                                         styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                                   NSWindowStyleMaskMiniaturizable
                                           backing:NSBackingStoreBuffered
                                             defer:NO];
    window.title = Tr(@"Set up Neo98");
    window.delegate = self;
    window.releasedWhenClosed = NO;
    NEO98DropView *view = [[NEO98DropView alloc] initWithFrame:NSMakeRect(0, 0, w, h)];
    [view registerForDraggedTypes:@[ NSPasteboardTypeFileURL ]];
    __weak NEO98Assistant *me = self;
    view.dropped = ^(NSString *path) {
        NEO98Assistant *strong = me;
        if (!strong || strong->task)
            return;
        if (HostSettings::IsDirectory(Utf8(path)))
            // After the drop has ended: the import asks first.
            dispatch_async(dispatch_get_main_queue(), ^{
                [strong existing:Utf8(path)];
            });
        else
            strong->isoField.stringValue = path;
    };
    window.contentView = view;
    formViews = [NSMutableArray array];
    titleLabel = Label(view, Tr(@"Install Windows 98"), NSMakeRect(24, h - 52, w - 48, 28), 20, true);
    descriptionLabel = Label(view, @"", NSMakeRect(24, h - 100, w - 48, 34));
    const NSUInteger formStart = view.subviews.count;
    CGFloat y = h - 136;
    Label(view, Tr(@"Windows 98 SE image, choose a file or drop it here:"), NSMakeRect(24, y, w - 48, 18));
    isoField = Field(view, Tr(@"ISO, ZIP or 7z file"), NSMakeRect(24, y - 28, w - 48 - 110, 24));
    isoButton = Button(view, Tr(@"Choose…"), self, @selector(chooseIso:), NSMakeRect(w - 24 - 104, y - 32, 104, 32));
    y -= 64;
    Label(view, Tr(@"Product key:"), NSMakeRect(24, y, w - 48, 18));
    keyField = Field(view, @"", NSMakeRect(24, y - 28, 350, 24));
    keyField.font = [NSFont monospacedSystemFontOfSize:14 weight:NSFontWeightRegular];
    keyField.formatter = [NEO98ProductKeyFormatter new];
    keyField.delegate = self;
    keyField.placeholderString = Tr(@"25-character product key");
    y -= 64;
    Label(view, Tr(@"Install location:"), NSMakeRect(24, y, w - 48, 18));
    folderField = Field(view, @"", NSMakeRect(24, y - 28, w - 48 - 110, 24));
    folderField.stringValue = Text(folder);
    folderButton = Button(view, Tr(@"Choose…"), self, @selector(chooseFolder:), NSMakeRect(w - 24 - 104, y - 32, 104, 32));
    y -= 62;
    toolsLabel = Label(view, @"", NSMakeRect(24, y - 22, w - 48 - 150, 40), 12);
    recheckButton = Button(view, Tr(@"Check again"), self, @selector(recheck:), NSMakeRect(w - 24 - 140, y - 18, 140, 32));
    claimBox = [NSButton checkboxWithTitle:Tr(@"Open Windows programs with Neo98")
                                    target:nil
                                    action:nil];
    claimBox.frame = NSMakeRect(22, 116, w - 48, 20);
    claimBox.state = NSControlStateValueOn;
    [view addSubview:claimBox];
    [formViews addObjectsFromArray:[view.subviews subarrayWithRange:NSMakeRange(formStart, view.subviews.count - formStart)]];
    // The progress page shares the window: status line, bar, the lines of setup.
    statusLabel = Label(view, @"", NSMakeRect(24, h - 150, w - 48, 20), 13, true);
    [self bar:YES];
    percentLabel = Label(view, @"", NSMakeRect(w - 24 - 60, h - 150, 60, 20), 13);
    percentLabel.font = [NSFont monospacedDigitSystemFontOfSize:13 weight:NSFontWeightRegular];
    percentLabel.textColor = NSColor.secondaryLabelColor;
    percentLabel.alignment = NSTextAlignmentRight;
    previewView = [[NSImageView alloc] initWithFrame:NSMakeRect(24, 192, w - 48, 364)];
    previewView.imageScaling = NSImageScaleProportionallyUpOrDown;
    previewView.imageAlignment = NSImageAlignCenter;
    [view addSubview:previewView];
    logScroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(24, 96, w - 48, h - 178 - 108)];
    logScroll.hasVerticalScroller = YES;
    logScroll.borderType = NSBezelBorder;
    logView = [[NSTextView alloc] initWithFrame:logScroll.bounds];
    logView.editable = NO;
    logView.font = [NSFont monospacedSystemFontOfSize:11 weight:NSFontWeightRegular];
    logView.autoresizingMask = NSViewWidthSizable;
    logScroll.documentView = logView;
    [view addSubview:logScroll];
    messageLabel = Label(view, @"", NSMakeRect(24, 62, w - 48, 40), 12);
    messageLabel.textColor = NSColor.systemRedColor;
    existingButton = Button(view, Tr(@"Use existing installation…"), self, @selector(useExisting:),
                            NSMakeRect(18, 16, 210, 32));
    cancelButton = Button(view, Tr(@"Quit"), self, @selector(cancel:), NSMakeRect(w - 24 - 220, 16, 100, 32));
    installButton = Button(view, Tr(@"Install"), self, @selector(install:), NSMakeRect(w - 24 - 112, 16, 112, 32));
    detailsButton = Button(view, Tr(@"Show details"), self, @selector(toggleDetails:), NSMakeRect(18, 16, 160, 32));
    cancelButton.keyEquivalent = @"\e";
    installButton.keyEquivalent = @"\r";
    [self showForm:YES];
    [self checkTools];
    [window center];
}
// Delete across automatic separators as one edit, preserving native undo.
- (BOOL)control:(NSControl *)control textView:(NSTextView *)editor doCommandBySelector:(SEL)command
{
    if (control != keyField || editor.selectedRange.length) return NO;
    const NSUInteger caret = editor.selectedRange.location;
    NSRange range = NSMakeRange(NSNotFound, 0);
    if (command == @selector(deleteBackward:) && caret >= 2 && [editor.string characterAtIndex:caret - 1] == '-')
        range = NSMakeRange(caret - 2, 2);
    else if (command == @selector(deleteForward:) && caret + 1 < editor.string.length && [editor.string characterAtIndex:caret] == '-')
        range = NSMakeRange(caret, 2);
    if (range.location == NSNotFound) return NO;
    [editor insertText:@"" replacementRange:range];
    return YES;
}
- (void)showForm:(BOOL)form
{
    showingForm = form;
    // Only the setup in a machine has a screen to show.
    const BOOL screen = !form && inMachine;
    const CGFloat height = form ? 500 : screen ? (showingDetails ? 752 : 640) : (showingDetails ? 420 : 236);
    NSRect frame = [window frameRectForContentRect:NSMakeRect(0, 0, 600, height)];
    frame.origin = NSMakePoint(NSMinX(window.frame), NSMaxY(window.frame) - NSHeight(frame)); // the title bar stays
    [window setFrame:frame display:YES];
    titleLabel.frame = NSMakeRect(24, height - 52, 552, 28);
    descriptionLabel.frame = NSMakeRect(24, height - 100, 552, 34);
    titleLabel.stringValue = Tr(!form && importing ? @"Import Windows 98" : @"Install Windows 98");
    descriptionLabel.stringValue = Tr(form
        ? @"Full Windows 98 SE ISO, ZIP or 7z in English, German, Spanish, French, Dutch or Russian. "
          @"For an old PC, choose the copy of its drive C: with “Use existing installation…”."
        : importing ? @"Neo98 copies the installation. The original stays as it is."
        : screen ? @"Windows Setup will restart several times."
                    : IntelMac ? @"On an Intel Mac this can take 15 minutes."
                               : @"This usually takes 2 to 4 minutes.");
    for (NSView *view in formViews) view.hidden = !form;
    recheckButton.hidden = !form || MissingTools().empty();
    statusLabel.frame = NSMakeRect(24, height - 146, 480, 20);
    percentLabel.frame = NSMakeRect(516, height - 146, 60, 20);
    progress.frame = NSMakeRect(24, height - 170, 552, 16);
    // A 4:3 screen with 24 points between it and the progress bar.
    previewView.frame = NSMakeRect(48, height - 572, 504, 378);
    logScroll.frame = NSMakeRect(24, 76, 552, screen ? 84 : 150);
    statusLabel.hidden = percentLabel.hidden = progress.hidden = form;
    previewView.hidden = !screen;
    logScroll.hidden = form || !showingDetails;
    messageLabel.hidden = !form;
    existingButton.hidden = installButton.hidden = !form;
    detailsButton.hidden = form;
    detailsButton.title = Tr(showingDetails ? @"Hide details" : @"Show details");
    cancelButton.title = Tr(form ? @"Quit" : @"Cancel");
    cancelButton.frame = NSMakeRect(form ? 344 : 464, 16, 112, 32);
    if (form) [progress stopAnimation:nil];
    else [progress startAnimation:nil];
}
// A bar of its own for each kind: one that has moved stays empty when it is to
// show a value.
- (void)bar:(BOOL)moving
{
    NSProgressIndicator *old = progress;
    progress = [[NSProgressIndicator alloc] initWithFrame:old ? old.frame : NSMakeRect(24, 0, 552, 16)];
    progress.indeterminate = moving;
    progress.maxValue = 100;
    progress.hidden = old.hidden;
    [window.contentView addSubview:progress];
    [old stopAnimation:nil];
    [old removeFromSuperview];
}
// 0 to 100, or -1 while nobody knows how far it is: the bar only moves then.
- (void)percent:(int)value
{
    if (progress.indeterminate != (value < 0)) [self bar:value < 0];
    progress.doubleValue = MAX(value, 0);
    percentLabel.stringValue = value < 0 ? @"" : [NSString stringWithFormat:@"%d %%", value];
    if (value < 0) [progress startAnimation:nil];
}
- (void)toggleDetails:(id)sender
{
    showingDetails = !showingDetails;
    [self showForm:showingForm];
}
- (bool)checkTools
{
    const auto missing = MissingTools();
    recheckButton.hidden = missing.empty();
    if (missing.empty())
    {
        toolsLabel.stringValue = Tr(@"Ready to install.");
        toolsLabel.textColor = NSColor.secondaryLabelColor;
        Say("tools ok");
        return true;
    }
    std::string names;
    for (const auto &name : missing)
        names += (names.empty() ? "" : " ") + name;
    toolsLabel.stringValue = Tr(@"Missing: %@", names);
    toolsLabel.textColor = NSColor.systemRedColor;
    Say("tools missing: " + names + "; " + BrewLine);
    return false;
}
// A double click on a program or `open program.exe` while the assistant shows:
// an ISO is the one to install from, anything else starts once the machine
// is set up (HostSetup::AssistantOpens).
- (void)application:(NSApplication *)application openURLs:(NSArray<NSURL *> *)urls
{
    for (NSURL *url in urls)
    {
        if (!url.isFileURL || !url.path)
            continue;
        if ([@[ @"iso", @"zip", @"7z" ] containsObject:url.pathExtension.lowercaseString])
        {
            if (!task)
                isoField.stringValue = url.path;
            continue;
        }
        opens.push_back(Utf8(url.path));
        Say("open " + Utf8(url.path) + " kept");
        messageLabel.textColor = NSColor.secondaryLabelColor;
        messageLabel.stringValue = Tr(@"%@ will open when Windows 98 is ready.", Utf8(url.lastPathComponent));
    }
}
- (void)message:(const std::string &)text
{
    messageLabel.textColor = NSColor.systemRedColor;
    messageLabel.stringValue = Tr(text);
    if (!text.empty())
        Say("message " + text);
}
- (void)recheck:(id)sender
{
    [self checkTools];
}
- (NSString *)choose:(NSString *)title files:(BOOL)files
{
    NSOpenPanel *panel = [NSOpenPanel openPanel];
    panel.title = Tr(title);
    panel.message = Tr(title);
    panel.prompt = Tr(@"Choose");
    panel.canChooseFiles = files;
    panel.canChooseDirectories = !files;
    panel.canCreateDirectories = YES;
    panel.allowsMultipleSelection = NO;
    return [panel runModal] == NSModalResponseOK ? panel.URL.path : nil;
}
- (void)chooseIso:(id)sender
{
    if (NSString *path = [self choose:@"Choose a Windows 98 SE image" files:YES])
        isoField.stringValue = path;
}
- (void)chooseFolder:(id)sender
{
    if (NSString *path = [self choose:@"Choose an install location" files:NO])
        folderField.stringValue = path;
}
- (void)useExisting:(id)sender
{
    if (NSString *path = [self choose:@"Choose an existing installation" files:NO])
        [self existing:Utf8(path)];
}
- (void)existing:(const std::string &)folder
{
    if (task)
        return;
    // A drive of Neo98 is used where it lies. The Windows of a real PC lacks
    // what setup leaves in a drive, and it may be somebody's only copy: the
    // machine is an imported copy of it.
    const std::string found = HostSettings::Ready(folder) ? folder : WindowsIn(folder);
    if (found.empty())
    {
        Say("existing " + folder + " refused");
        [self message:"No Windows 98 installation found in: " + folder +
                      ". Choose the folder that contains the WINDOWS folder."];
        return;
    }
    if (!HostSettings::Ready(found))
        return [self import:found];
    Say("existing " + found + " accepted");
    machine = found;
    [self end:YES];
}
- (void)import:(const std::string &)source
{
    const std::string folder =
        ImportFolder(source, Utf8([folderField.stringValue stringByExpandingTildeInPath]));
    if (folder.empty())
        return [self message:"Choose an install location that has no Windows yet."];
    if (!headless)
    {
        NSAlert *alert = [NSAlert new];
        alert.messageText = Tr(@"Import this Windows 98 installation?");
        alert.informativeText =
            [NSString stringWithFormat:Tr(@"Neo98 copies %@ to %@ and starts Windows from the copy. The original stays as it is."),
                                       Text(source), Text(folder)];
        [alert addButtonWithTitle:Tr(@"Import")];
        [alert addButtonWithTitle:Tr(@"Cancel")];
        if ([alert runModal] != NSAlertFirstButtonReturn)
            return;
    }
    [self message:""];
    if (!HostSettings::MakeDirectories(folder))
        return [self message:"Could not create the folder: " + folder];
    machine = folder;
    importing = YES;
    inMachine = NO;
    statusLabel.stringValue = Tr(@"Starting the import…");
    [self showForm:NO];
    [self percent:-1];
    if ([self launch:@[ @"-B", Text(SetupScript("win98_import.py")), Text(source), @"--target", Text(folder + "/C") ]
                 key:nil])
        Say("import started source=" + source + " folder=" + folder);
}
- (void)install:(id)sender
{
    if (task)
        return;
    [self message:""];
    const std::string iso = Utf8([isoField.stringValue stringByExpandingTildeInPath]),
                      folder = Utf8([folderField.stringValue stringByExpandingTildeInPath]);
    // The Windows of an old PC as the install location is the one to use, not
    // a place for another one inside it.
    if (!folder.empty() && folder[0] == '/' && !HostSettings::Ready(folder) && HoldsWindows(folder))
        return [self existing:folder];
    if (iso.empty() || !HostSettings::Exists(iso))
        return [self message:"Choose a Windows 98 SE ISO, ZIP or 7z file."];
    if (folder.empty() || folder[0] != '/')
        return [self message:"Choose an install location."];
    if (HostSettings::Ready(folder))
        return [self existing:folder];
    const bool waiting = InstalledDiskWaiting();
    if (!waiting && ![self checkTools])
    {
        Say("install refused: tools");
        return [self message:std::string("Some required tools are missing. Run in Terminal: ") + BrewLine +
                             ", then click \"Check again\"."];
    }
    if (!waiting && !KeyLooksRight(keyField.stringValue))
    {
        Say("install refused: key");
        return [self message:"Enter the 25-character product key."];
    }
    if (!HostSettings::MakeDirectories(folder) || !HostSettings::MakeDirectories(WorkDirectory()))
        return [self message:"Could not create the folder: " + folder];
    machine = folder;
    importing = NO;
    // The app started with --setup-qemu installs in a QEMU machine, as on Linux; without it Windows' own Setup
    // engine runs in Contents/MacOS/neo98-cli where the app has one (tools/setup_win98.py, tools/direct_setup.py).
    inMachine = [NSProcessInfo.processInfo.arguments containsObject:@"--setup-qemu"];
    statusLabel.stringValue = Tr(@"Starting installation…");
    [self showForm:NO];
    [self percent:-1];
    previewDirectory = [NSTemporaryDirectory() stringByAppendingPathComponent:[[NSUUID UUID] UUIDString]];
    if (![[NSFileManager defaultManager] createDirectoryAtPath:previewDirectory withIntermediateDirectories:NO
            attributes:@{NSFilePosixPermissions: @0700} error:nil])
    { [self showForm:YES]; return [self message:"Could not create the preview folder."]; }
    previewPath = [previewDirectory stringByAppendingPathComponent:@"live.png"];
    previewView.image = nil;
    // The key goes down the pipe and nowhere else.
    NSMutableArray<NSString *> *arguments = [@[
        @"-B", Text(SetupScript()), @"--user", @"--iso", Text(iso), @"--target", Text(folder + "/C"), @"--work",
        Text(WorkDirectory()), @"--key-stdin", @"--preview", previewPath
    ] mutableCopy];
    if (inMachine) [arguments addObject:@"--qemu"];
    if (![self launch:arguments key:keyField.stringValue])
        return;
    __weak NEO98Assistant *me = self;
    previewTimer = [NSTimer scheduledTimerWithTimeInterval:0.5 repeats:YES block:^(NSTimer *) {
        NEO98Assistant *strong = me;
        if (!strong) return;
        NSData *data = [NSData dataWithContentsOfFile:strong->previewPath];
        NSImage *frame = data ? [[NSImage alloc] initWithData:data] : nil;
        if (frame) strong->previewView.image = frame;
    }];
    Say("install started iso=" + iso + " folder=" + folder);
}
// Starts a Python script of setup; its lines and its end come back through
// line: and ended:. `key` is the line it reads from its standard input.
- (BOOL)launch:(NSArray<NSString *> *)arguments key:(NSString *)key
{
    cancelled = NO;
    partial = [NSMutableData data];
    logView.string = @"";
    task = [NSTask new];
    task.executableURL = [NSURL fileURLWithPath:Text(SetupPython())];
    // -B: no __pycache__ inside the signed bundle.
    task.arguments = arguments;
    std::string path;
    for (const auto &directory : ToolDirectories())
        path += directory + ":";
    task.environment = @{
        @"PATH" : Text(path + "/usr/bin:/bin:/usr/sbin:/sbin"),
        @"HOME" : Text(HostSettings::Home()),
        @"PYTHONDONTWRITEBYTECODE" : @"1",
        @"PYTHONUNBUFFERED" : @"1",
        @"LC_ALL" : @"en_US.UTF-8",
        @"NEO98_TOOLKIT" : Text(Toolkit()),
    };
    NSPipe *input = [NSPipe pipe], *output = [NSPipe pipe];
    task.standardInput = input;
    task.standardOutput = output;
    task.standardError = output;
    __weak NEO98Assistant *me = self;
    output.fileHandleForReading.readabilityHandler = ^(NSFileHandle *handle) {
        NSData *data = handle.availableData;
        if (data.length)
            dispatch_async(dispatch_get_main_queue(), ^{
                [me received:data];
            });
    };
    task.terminationHandler = ^(NSTask *ended) {
        dispatch_async(dispatch_get_main_queue(), ^{
            [me ended:ended.terminationStatus];
        });
    };
    NSError *error = nil;
    if (![task launchAndReturnError:&error])
    {
        task = nil;
        [self stopPreview];
        [self showForm:YES];
        [self message:"Could not start Python: " + Utf8(error.localizedDescription)];
        return NO;
    }
    @try
    {
        if (key)
            [input.fileHandleForWriting
                writeData:[[key stringByAppendingString:@"\n"] dataUsingEncoding:NSUTF8StringEncoding]];
        [input.fileHandleForWriting closeFile];
    }
    @catch (NSException *)
    {
    }
    return YES;
}
- (void)received:(NSData *)data
{
    [partial appendData:data];
    for (;;)
    {
        const char *bytes = (const char *)partial.bytes;
        const void *newline = memchr(bytes, '\n', partial.length);
        if (!newline)
            break;
        const NSUInteger length = (const char *)newline - bytes;
        std::string line(bytes, length);
        [partial replaceBytesInRange:NSMakeRange(0, length + 1) withBytes:nullptr length:0];
        [self line:line];
    }
}
- (void)line:(const std::string &)line
{
    if (line.empty())
        return;
    // "progress: 42", or "progress: none" when the setup goes on in a QEMU machine.
    if (!line.compare(0, 10, "progress: "))
    {
        Say("progress " + line.substr(10));
        const bool known = isdigit((unsigned char)line[10]);
        [self percent:known ? atoi(line.c_str() + 10) : -1];
        if (!known && !inMachine && !importing)
        {
            inMachine = YES;
            [self showForm:NO];
        }
        return;
    }
    Say("status " + line);
    [logView.textStorage appendAttributedString:[[NSAttributedString alloc]
                                                    initWithString:[Text(line) stringByAppendingString:@"\n"]
                                                        attributes:@{
                                                            NSFontAttributeName : logView.font,
                                                            NSForegroundColorAttributeName : NSColor.textColor
                                                        }]];
    [logView scrollToEndOfDocument:nil];
    if (!line.compare(0, 7, "setup: "))
    {
        // "5 min elapsed, 300 MiB written to disk" is two texts.
        NSMutableArray<NSString *> *parts = [NSMutableArray array];
        const bool time = line.find(" min elapsed, ") != std::string::npos;
        for (NSString *part in time ? [Text(line.substr(7)) componentsSeparatedByString:@", "] : @[ Text(line.substr(7)) ])
            [parts addObject:Tr(part)];
        NSString *text = [parts componentsJoinedByString:@", "];
        if (text.length)
            text = [[text substringToIndex:1].localizedUppercaseString stringByAppendingString:[text substringFromIndex:1]];
        statusLabel.stringValue = text;
    }
    if (!cancelOn.empty() && line.find(cancelOn) != std::string::npos)
    {
        cancelOn.clear();
        [self cancel:nil];
    }
}
- (void)stopPreview
{
    [previewTimer invalidate]; previewTimer = nil;
    previewView.image = nil;
    if (previewDirectory) [[NSFileManager defaultManager] removeItemAtPath:previewDirectory error:nil];
    previewDirectory = nil; previewPath = nil;
}
- (void)ended:(int)status
{
    [self stopPreview];
    NSFileHandle *reading = [task.standardOutput fileHandleForReading];
    reading.readabilityHandler = nil;
    if (NSData *rest = [reading readDataToEndOfFile]; rest.length)
        [self received:rest];
    if (partial.length)
        [self line:std::string((const char *)partial.bytes, partial.length)];
    task = nil;
    Say("finished code=" + std::to_string(status));
    if (finished)
        return [self end:NO];
    if (status == 0 && HostSettings::Ready(machine))
        return [self end:YES];
    [self showForm:YES];
    if (cancelled)
    {
        [self message:importing ? "Import cancelled." : "Installation cancelled."];
        messageLabel.textColor = NSColor.secondaryLabelColor;
    }
    else if (status == 3)
    {
        // The key: missing, malformed or refused by Windows Setup. Setup has
        // removed what it made; the next Install starts from the beginning.
        [self message:"Windows Setup did not accept the product key. Check it and click Install again."];
        keyField.stringValue = @"";
        [keyField.window makeFirstResponder:keyField];
    }
    else
    {
        NSString *last = [[logView.string componentsSeparatedByString:@"\n"]
            filteredArrayUsingPredicate:[NSPredicate predicateWithFormat:@"length > 0"]]
                             .lastObject;
        [self message:(importing ? "Import failed. " : "Installation failed. ") + Utf8(last)];
    }
    [self runScript];
}
// Cancel during the installation stops setup, which removes what it made;
// Quit on the form leaves the app.
- (void)cancel:(id)sender
{
    if (task)
    {
        cancelled = YES;
        Say("cancel");
        statusLabel.stringValue = Tr(@"Cancelling…");
        [task terminate];
        return;
    }
    [self end:NO];
}
- (BOOL)windowShouldClose:(NSWindow *)sender
{
    if (task)
    {
        finished = YES;
        cancelled = YES;
        [task terminate];
        return NO;
    }
    [self end:NO];
    return NO;
}
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)sender
{
    [self windowShouldClose:window];
    return NSTerminateCancel;
}
- (void)end:(BOOL)okay
{
    success = okay;
    finished = YES;
    [NSApp stop:nil];
    // stop: takes effect after the next event.
    [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                        location:NSZeroPoint
                                   modifierFlags:0
                                       timestamp:0
                                    windowNumber:0
                                         context:nil
                                         subtype:0
                                           data1:0
                                           data2:0]
             atStart:YES];
}
// The steps of NEO98_HOST_WIZARD, up to one that waits for setup to end.
- (void)runScript
{
    while (!finished && !task && nextStep < steps.size())
    {
        const std::string step = steps[nextStep++];
        const auto equals = step.find('=');
        const std::string name = step.substr(0, equals), value = equals == std::string::npos ? "" : step.substr(equals + 1);
        if (name == "iso")
            isoField.stringValue = Text(value);
        else if (name == "key")
            keyField.stringValue = Text(value);
        else if (name == "folder")
            folderField.stringValue = Text(value);
        else if (name == "check")
            [self checkTools];
        else if (name == "cancel-on")
            cancelOn = value;
        else if (name == "install")
            [self install:nil];
        else if (name == "open")
            [self application:NSApp openURLs:@[ [NSURL fileURLWithPath:Text(value)] ]];
        else if (name == "existing")
            [self existing:value];
        else if (name == "quit")
            [self end:NO];
        if (name != "key")
            Say("step " + step);
    }
    // Without a person nobody presses Quit after the last step.
    if (headless && !finished && !task && nextStep >= steps.size())
        [self end:NO];
}
@end

namespace HostSetup
{
namespace
{
std::vector<std::string> assistant_opens;
}
const std::vector<std::string> &AssistantOpens() { return assistant_opens; }
bool RunAssistant(HostSettings::Settings &settings)
{
    @autoreleasepool
    {
        const bool headless = Headless();
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:headless ? NSApplicationActivationPolicyProhibited
                                            : NSApplicationActivationPolicyRegular];
        AssistantMenu();
        NEO98Assistant *assistant = [NEO98Assistant new];
        assistant->headless = headless;
        if (const char *script = getenv("NEO98_HOST_WIZARD"))
        {
            std::string text = script;
            size_t at = 0;
            while (at < text.size())
            {
                size_t end = text.find(';', at);
                if (end == std::string::npos)
                    end = text.size();
                if (end > at)
                    assistant->steps.push_back(text.substr(at, end - at));
                at = end + 1;
            }
        }
        [assistant build:settings.machine.empty() ? FreeDefaultMachine() : settings.machine];
        NSApp.delegate = assistant;
        Say(std::string("shown settings=") + HostSettings::File());
        if (!headless)
        {
            [assistant->window makeKeyAndOrderFront:nil];
            [NSApp activateIgnoringOtherApps:YES];
        }
        // The machine folder chosen in the settings can hold the Windows of an
        // old PC: its import is what the person came for.
        const std::string wanted = assistant->steps.empty() ? WindowsIn(settings.machine) : std::string();
        dispatch_async(dispatch_get_main_queue(), ^{
            if (!wanted.empty())
                [assistant existing:wanted];
            [assistant runScript];
        });
        [NSApp run];
        [assistant->window orderOut:nil];
        NSApp.delegate = nil;
        if (!assistant->success)
        {
            Say("quit");
            return false;
        }
        settings.machine = assistant->machine;
        assistant_opens = assistant->opens;
        if (assistant->claimBox.state == NSControlStateValueOn)
            ClaimFileTypes();
        const bool saved = HostSettings::Save(settings);
        Say("ready machine=" + settings.machine + (saved ? "" : " (settings not written)"));
        return true;
    }
}

namespace
{
NSWindow *preferences;
std::string chosen_machine;
bool chosen = false, chosen_restart = false;
}
} // namespace HostSetup

@interface NEO98Preferences : NSObject
- (void)chooseMachine:(id)sender;
- (void)reveal:(id)sender;
- (void)close:(id)sender;
@property(copy) NSString *machine;
@end
@implementation NEO98Preferences
- (void)chooseMachine:(id)sender
{
    NSOpenPanel *panel = [NSOpenPanel openPanel];
    panel.title = panel.message = Tr(@"Choose another machine folder");
    panel.prompt = Tr(@"Choose");
    panel.canChooseFiles = NO;
    panel.canChooseDirectories = YES;
    panel.canCreateDirectories = YES;
    if ([panel runModal] != NSModalResponseOK)
        return;
    std::string folder = Utf8(panel.URL.path);
    // The folder above a drive of Neo98 means that drive.
    const std::string found = HostSettings::Ready(folder) ? folder : WindowsIn(folder);
    if (HostSettings::Ready(found))
        folder = found;
    NSAlert *alert = [NSAlert new];
    if (HostSettings::Ready(folder))
    {
        alert.messageText = Tr(@"Machine folder changed");
        alert.informativeText = Tr(@"%@ will be drive C: after the next machine restart.", HostSettings::DriveC(folder));
    }
    else if (!found.empty())
    {
        alert.messageText = Tr(@"This Windows 98 has to be imported first");
        alert.informativeText = Tr(@"After restarting, the assistant will offer to copy it into a machine of its own.");
    }
    else
    {
        alert.messageText = Tr(@"This folder has no Windows 98 installation");
        alert.informativeText = Tr(@"After restarting, the assistant will help you set up Windows in this folder.");
    }
    [alert addButtonWithTitle:Tr(@"Restart now")];
    [alert addButtonWithTitle:Tr(@"Later")];
    [alert addButtonWithTitle:Tr(@"Cancel")];
    const NSModalResponse answer = [alert runModal];
    if (answer == NSAlertThirdButtonReturn)
        return;
    HostSetup::chosen_machine = folder;
    HostSetup::chosen = true;
    HostSetup::chosen_restart = answer == NSAlertFirstButtonReturn;
    [HostSetup::preferences close];
}
- (void)reveal:(id)sender
{
    [NSWorkspace.sharedWorkspace selectFile:nil inFileViewerRootedAtPath:self.machine];
}
- (void)close:(id)sender
{
    [HostSetup::preferences close];
}
@end

namespace HostSetup
{
namespace
{
NEO98Preferences *preferences_target;
}

void ShowPreferences(const Info &info)
{
    // The log in English, the window in the language of the Mac.
    std::string text;
    NSMutableString *shown = [NSMutableString string];
    auto row = [&](const std::string &name, const std::string &value) {
        text += name + ": " + value + "\n";
        [shown appendFormat:@"%@: %@\n", Tr(name), HostText::Fixed(Text(value))];
    };
    row("Machine folder", info.machine.empty() ? "(none)" : info.machine);
    row("Drive C", info.drive_c);
    for (char letter = 'D'; letter <= 'Z'; ++letter)
        if (!info.drives[letter - 'A'].empty())
            row(std::string("Drive ") + letter, info.drives[letter - 'A']);
    row("CD-ROM", info.cdrom.empty() ? "no media" : std::string(1, info.cdrom_letter ? info.cdrom_letter : '?') +
                                                               ": " + info.cdrom);
    row("Scale", info.fullscreen ? "Fullscreen" : std::to_string(info.scale) + "x");
    row("Network", info.online ? "connected" : "disconnected");
    row("Logs", info.logs);
    row("Settings file", info.settings_file);
    size_t at = 0;
    while (at < text.size())
    {
        const auto end = text.find('\n', at);
        printf("NEO98 HOST preferences %s\n", text.substr(at, end - at).c_str());
        at = end + 1;
    }
    fflush(stdout);
    if (Headless())
        return;
    @autoreleasepool
    {
        if (preferences)
            [preferences close];
        const CGFloat w = 620, h = 330;
        preferences = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, w, h)
                                                  styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
                                                    backing:NSBackingStoreBuffered
                                                      defer:NO];
        preferences.title = Tr(@"Settings");
        preferences.releasedWhenClosed = NO;
        NSView *view = preferences.contentView;
        preferences_target = [NEO98Preferences new];
        preferences_target.machine = Text(info.machine);
        Label(view, Tr(@"Machine"), NSMakeRect(24, h - 46, w - 48, 24), 16, true);
        NSTextField *body = Label(view, shown, NSMakeRect(24, 92, w - 48, h - 146), 12);
        body.selectable = YES;
        Label(view,
              Tr(@"Change drives, CD-ROM, scale and networking in the menu bar. Settings are saved here. "
                           @"A new machine folder takes effect after restarting the machine."),
              NSMakeRect(24, 54, w - 48, 34), 11)
            .textColor = NSColor.secondaryLabelColor;
        Button(view, Tr(@"Choose another machine folder …"), preferences_target, @selector(chooseMachine:),
               NSMakeRect(18, 12, 270, 32));
        Button(view, Tr(@"Show in Finder"), preferences_target, @selector(reveal:), NSMakeRect(292, 12, 180, 32));
        Button(view, Tr(@"Close"), preferences_target, @selector(close:), NSMakeRect(w - 24 - 110, 12, 110, 32))
            .keyEquivalent = @"\r";
        [preferences center];
        [NSApp activateIgnoringOtherApps:YES];
        [preferences makeKeyAndOrderFront:nil];
    }
}

bool TakeMachineChoice(std::string &machine, bool &restart)
{
    if (!chosen)
        return false;
    chosen = false;
    machine = chosen_machine;
    restart = chosen_restart;
    return true;
}

bool ChooseMachine(const std::string &folder)
{
    if (folder.empty() || folder[0] != '/')
        return false;
    chosen_machine = folder;
    chosen = true;
    chosen_restart = false;
    return true;
}
} // namespace HostSetup
