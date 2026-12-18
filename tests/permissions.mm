// Test the real start action with a simulated OS, without reading the desktop
// or requesting/changing a user's permissions.
#import <Cocoa/Cocoa.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>
#include <cstdio>
static int queries=0,requests=0;
static NSError *simulatedError;
@interface TestContent : NSObject
@property(readonly) NSArray<SCDisplay *> *displays;
+ (void)getShareableContentExcludingDesktopWindows:(BOOL)skip onScreenWindowsOnly:(BOOL)only completionHandler:(void (^)(TestContent *, NSError *))completion;
@end
@implementation TestContent
- (NSArray<SCDisplay *> *)displays {return @[];}
+ (void)getShareableContentExcludingDesktopWindows:(BOOL)skip onScreenWindowsOnly:(BOOL)only completionHandler:(void (^)(TestContent *, NSError *))completion {
    ++queries;
    completion(simulatedError?nil:[TestContent new],simulatedError);
}
@end
#define CGPreflightScreenCaptureAccess() false
#define CGRequestScreenCaptureAccess() (++requests,false)
#define SCShareableContent TestContent
#define SNAP_TEST
#include "../src/Mac.mm"
#undef SCShareableContent
#undef CGRequestScreenCaptureAccess
#undef CGPreflightScreenCaptureAccess

@interface PermissionProbe : AppDelegate
@property BOOL finished;
@property BOOL askedForSettings;
@end
@implementation PermissionProbe
- (void)failure:(BOOL)permission {
    self.finished=YES;
    self.askedForSettings=permission;
    self.busy=NO;
}
@end
static bool check(NSError *error,bool settings){
    queries=requests=0;
    simulatedError=error;
    PermissionProbe *probe=[PermissionProbe new];
    [probe start];
    [probe start];
    NSDate *deadline=[NSDate dateWithTimeIntervalSinceNow:2];
    while(!probe.finished && deadline.timeIntervalSinceNow>0)
        [NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:.02]];
    printf("ScreenCaptureKit=%d extraRequests=%d settings=%d expected=%d\n",queries,requests,probe.askedForSettings,settings);
    return probe.finished && queries==1 && requests==0 && bool(probe.askedForSettings)==settings;
}
int main(){
    @autoreleasepool{
        [NSApplication sharedApplication];
        if(!check(nil,false)) return 1;
        if(!check([NSError errorWithDomain:SCStreamErrorDomain code:SCStreamErrorUserDeclined userInfo:nil],true)) return 2;
        if(!check([NSError errorWithDomain:SCStreamErrorDomain code:SCStreamErrorInternalError userInfo:nil],false)) return 3;
        if(!check([NSError errorWithDomain:@"other" code:SCStreamErrorUserDeclined userInfo:nil],false)) return 4;
        return 0;
    }
}
