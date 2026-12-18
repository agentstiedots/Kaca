// Optional live check. No files, clipboard writes, or permission requests.
#define SNAP_TEST
#include "../src/Mac.mm"
#include <cstdio>

@interface Probe : AppDelegate
@property BOOL done;
@property BOOL success;
@end
@implementation Probe
- (void)failure:(BOOL)permission { self.done=YES; }
- (void)displayImage:(CGImageRef)img screen:(NSScreen *)screen {
    auto pixels=readImage(img);
    self.success=pixels.w==round(screen.frame.size.width*screen.backingScaleFactor) &&
                 pixels.h==round(screen.frame.size.height*screen.backingScaleFactor);
    printf("ScreenCaptureKit returned %d x %d pixels, scale %.1f\n",pixels.w,pixels.h,screen.backingScaleFactor);
    self.done=YES;
}
@end

int main() {
    @autoreleasepool {
        [NSApplication sharedApplication];
        if(!CGPreflightScreenCaptureAccess()){
            puts("Skipped live test: permission not granted.");
            return 77;
        }
        Probe *probe=[Probe new];
        [probe start];
        NSDate *deadline=[NSDate dateWithTimeIntervalSinceNow:8];
        while(!probe.done && deadline.timeIntervalSinceNow>0)
            [NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        return probe.success?0:1;
    }
}
