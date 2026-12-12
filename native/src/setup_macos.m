#import <AppKit/NSApplication.h>
#import <AppKit/NSMenu.h>
#import <AppKit/NSMenuItem.h>
#include <stdbool.h>

/* SDL's default application menu has no Edit menu. AppKit's open panel
 * needs these key equivalents, routed to its own first responder. */
void setup_macos_picker_menu(bool show) {
    static NSMenuItem *pickerEditItem;
    NSMenu *mainMenu = [NSApp mainMenu];
    if (!show) {
        if (pickerEditItem) {
            [mainMenu removeItem:pickerEditItem];
            [pickerEditItem release];
            pickerEditItem = nil;
        }
        return;
    }
    if (!mainMenu || pickerEditItem || [mainMenu itemWithTitle:@"Edit"]) return;
    NSMenu *editMenu = [[NSMenu alloc] initWithTitle:@"Edit"];
    [editMenu addItemWithTitle:@"Cut" action:@selector(cut:) keyEquivalent:@"x"];
    [editMenu addItemWithTitle:@"Copy" action:@selector(copy:) keyEquivalent:@"c"];
    [editMenu addItemWithTitle:@"Paste" action:@selector(paste:) keyEquivalent:@"v"];
    [editMenu addItem:[NSMenuItem separatorItem]];
    [editMenu addItemWithTitle:@"Select All" action:@selector(selectAll:) keyEquivalent:@"a"];
    pickerEditItem = [[NSMenuItem alloc] initWithTitle:@"Edit" action:nil keyEquivalent:@""];
    [pickerEditItem setSubmenu:editMenu];
    [editMenu release];
    [mainMenu insertItem:pickerEditItem atIndex:MIN(1,[mainMenu numberOfItems])];
}
