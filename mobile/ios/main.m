#import <UIKit/UIKit.h>
#import <WebKit/WebKit.h>
#import <AVFoundation/AVFoundation.h>

// Keep volume and fades independent of the device's system volume. Only load
// numbered recordings already present in the app, never URLs supplied by JS.
@interface MusicHandler : NSObject <WKScriptMessageHandler>
@property(nonatomic, strong) AVAudioPlayer *current;
@property(nonatomic, strong) AVAudioPlayer *outgoing;
@property(nonatomic, copy) NSString *recording;
@end

@implementation MusicHandler
- (void)userContentController:(WKUserContentController *)controller didReceiveScriptMessage:(WKScriptMessage *)message {
    if (!message.frameInfo.mainFrame || ![message.body isKindOfClass:NSDictionary.class]) return;
    NSDictionary *request = message.body;
    NSString *key = request[@"id"];
    if (![key isKindOfClass:NSString.class] || !key.length || key.length > 12 ||
        [key rangeOfCharacterFromSet:NSCharacterSet.decimalDigitCharacterSet.invertedSet].location != NSNotFound) return;
    float gain = MIN(1.f, MAX(0.f, [request[@"volume"] floatValue] / 100.f)) * .42f;
    BOOL duck = [request[@"duck"] boolValue];
    if (gain == 0) {
        [self.outgoing stop];
        [self.current pause];
        return;
    }
    BOOL changed = ![key isEqualToString:self.recording];
    if (changed) {
        NSURL *url = [NSBundle.mainBundle URLForResource:[@"score_" stringByAppendingString:key]
                                          withExtension:@"m4a" subdirectory:@"www"];
        if (!url) return;
        AVAudioPlayer *next = [[AVAudioPlayer alloc] initWithContentsOfURL:url error:nil];
        if (!next) return;
        next.numberOfLoops = -1;
        next.volume = 0;
        [next prepareToPlay];
        if ([request[@"sync"] boolValue]) next.currentTime = self.current.currentTime;
        [self.outgoing stop];
        self.outgoing = self.current;
        [self.outgoing setVolume:0 fadeDuration:.78];
        __weak AVAudioPlayer *old = self.outgoing;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 800 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
            [old stop];
        });
        self.current = next;
        self.recording = key;
    }
    if (!self.current.playing) [self.current play];
    [self.current setVolume:gain * (duck ? .27f : 1.f) fadeDuration:changed ? .78 : (duck ? .072 : .48)];
}
@end

@interface SaveHandler : NSObject <WKScriptMessageHandler>
@end

@interface GameController : UIViewController <WKNavigationDelegate>
@property(nonatomic, strong) NSURL *page;
@end

@implementation GameController
- (void)prepareSaves:(WKUserContentController *)controller {
    // Bundle paths can change between installs. Keep a stable native copy of the journals.
    NSUserDefaults *defaults = NSUserDefaults.standardUserDefaults;
    NSDictionary *saves = [defaults dictionaryForKey:@"RiskSaves"] ?: @{};
    NSData *data = [NSJSONSerialization dataWithJSONObject:saves options:0 error:nil];
    NSString *json = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
    NSString *script = [@"window.riskSaves=" stringByAppendingString:json];
    [controller removeAllUserScripts];
    [controller addUserScript:[[WKUserScript alloc]
        initWithSource:script injectionTime:WKUserScriptInjectionTimeAtDocumentStart forMainFrameOnly:YES]];
}
- (void)loadView {
    WKWebViewConfiguration *config = [[WKWebViewConfiguration alloc] init];
    config.allowsInlineMediaPlayback = YES;
    config.mediaTypesRequiringUserActionForPlayback = WKAudiovisualMediaTypeNone;
    [self prepareSaves:config.userContentController];
    [config.userContentController addScriptMessageHandler:[SaveHandler new] name:@"save"];
    [config.userContentController addScriptMessageHandler:[MusicHandler new] name:@"music"];
    WKWebView *web = [[WKWebView alloc] initWithFrame:CGRectZero configuration:config];
    web.navigationDelegate = self;
    web.opaque = NO;
    web.backgroundColor = [UIColor colorWithRed:0.035 green:0.094 blue:0.125 alpha:1];
    web.scrollView.bounces = NO;
    web.scrollView.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
    self.view = web;
    self.page = [NSBundle.mainBundle URLForResource:@"index" withExtension:@"html" subdirectory:@"www"];
    [web loadFileURL:self.page allowingReadAccessToURL:self.page.URLByDeletingLastPathComponent];
}
- (void)webView:(WKWebView *)web decidePolicyForNavigationAction:(WKNavigationAction *)action
 decisionHandler:(void (^)(WKNavigationActionPolicy))decision {
    decision([action.request.URL isEqual:self.page] ? WKNavigationActionPolicyAllow : WKNavigationActionPolicyCancel);
}
- (void)webViewWebContentProcessDidTerminate:(WKWebView *)web {
    // Rebuild the startup script with the latest saved orders.
    [self prepareSaves:web.configuration.userContentController];
    [web loadFileURL:self.page allowingReadAccessToURL:self.page.URLByDeletingLastPathComponent];
}
- (UIStatusBarStyle)preferredStatusBarStyle { return UIStatusBarStyleLightContent; }
@end

@implementation SaveHandler
- (void)userContentController:(WKUserContentController *)controller didReceiveScriptMessage:(WKScriptMessage *)message {
    if (!message.frameInfo.mainFrame || ![message.body isKindOfClass:NSDictionary.class]) return;
    NSUserDefaults *defaults = NSUserDefaults.standardUserDefaults;
    NSMutableDictionary *saves = [[defaults dictionaryForKey:@"RiskSaves"] mutableCopy] ?: [NSMutableDictionary dictionary];
    for (NSString *key in @[@"media",@"medals",@"match",@"campaign0",@"campaign1",@"campaign2",@"campaign3",@"campaign4"]) {
        NSString *value = message.body[key];
        if ([value isKindOfClass:NSString.class]) saves[key] = value;
    }
    [defaults setObject:saves forKey:@"RiskSaves"];
}
@end

@interface App : UIResponder <UIApplicationDelegate>
@end
@implementation App
@end

@interface GameScene : UIResponder <UIWindowSceneDelegate>
@property(nonatomic, strong) UIWindow *window;
@end
@implementation GameScene
- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)session
      options:(UISceneConnectionOptions *)connectionOptions {
    self.window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene *)scene];
    self.window.rootViewController = [GameController new];
    [self.window makeKeyAndVisible];
}
@end

int main(int argc, char **argv) {
    @autoreleasepool {
        return UIApplicationMain(argc, argv, nil, NSStringFromClass(App.class));
    }
}
