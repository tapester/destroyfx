// opens the plugin's editor in a real window, lets it run, and saves a screenshot
// usage: guitest <plugin binary> <output png>
#import <Cocoa/Cocoa.h>
#include <clap/clap.h>
#include <dlfcn.h>
#include <stdio.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAILED line %d: %s\n", __LINE__, #x); return 1; } } while (0)

static const void* hostExtension(const clap_host_t* host, const char* id) { return NULL; }
static void hostNothing(const clap_host_t* host) {}

int main(int argc, char** argv)
{
  @autoreleasepool {
    CHECK(argc == 3);
    [NSApplication sharedApplication];
    void* library = dlopen(argv[1], RTLD_NOW);
    CHECK(library);
    const clap_plugin_entry_t* entry = dlsym(library, "clap_entry");
    CHECK(entry && entry->init(argv[1]));
    const clap_plugin_factory_t* factory = entry->get_factory(CLAP_PLUGIN_FACTORY_ID);
    static const clap_host_t host = {CLAP_VERSION_INIT, NULL, "guitest", "", "", "1", hostExtension, hostNothing, hostNothing, hostNothing};
    const clap_plugin_t* plugin = factory->create_plugin(factory, &host, factory->get_plugin_descriptor(factory, 0)->id);
    CHECK(plugin && plugin->init(plugin));
    const clap_plugin_gui_t* gui = plugin->get_extension(plugin, CLAP_EXT_GUI);
    CHECK(gui);
    uint32_t width = 0, height = 0;
    // twice, since hosts close and reopen editors
    for (int i = 0; i < 2; i++) {
      CHECK(gui->create(plugin, CLAP_WINDOW_API_COCOA, false));
      CHECK(gui->get_size(plugin, &width, &height));
      NSWindow* window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, width, height)
        styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
      window.releasedWhenClosed = NO;
      NSView* view = window.contentView;
      clap_window_t parent = {CLAP_WINDOW_API_COCOA, {.cocoa = (__bridge void*)view}};
      CHECK(gui->set_parent(plugin, &parent));
      CHECK(gui->show(plugin));
      [window orderFront:nil];
      [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:1.0]];
      CHECK(view.subviews.count > 0);
      NSBitmapImageRep* bitmap = [view bitmapImageRepForCachingDisplayInRect:view.bounds];
      [view cacheDisplayInRect:view.bounds toBitmapImageRep:bitmap];
      NSData* png = [bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
      CHECK([png writeToFile:@(argv[2]) atomically:YES]);
      gui->destroy(plugin);
      [window close];
    }
    plugin->destroy(plugin);
    entry->deinit();
    printf("editor %ux%u opened and closed\n", width, height);
  }
  return 0;
}
