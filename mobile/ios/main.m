#import <arpa/inet.h>
#import <sys/socket.h>
#import <unistd.h>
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

// WKWebView cannot independently attenuate the MP4 effects and speech stems.
@interface Mixer : NSObject <WKScriptMessageHandler>
@property(nonatomic, strong) AVAudioPlayer *cue;
@property(nonatomic, strong) AVPlayer *effects;
@property(nonatomic, strong) AVPlayer *voice;
@property(nonatomic, copy) NSString *stem;
@end

@implementation Mixer
- (NSURL *)resource:(NSString *)name type:(NSString *)type {
    NSCharacterSet *allowed = [NSCharacterSet characterSetWithCharactersInString:
        @"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_"];
    if (name.length > 96 || [name rangeOfCharacterFromSet:allowed.invertedSet].location != NSNotFound) return nil;
    return [NSBundle.mainBundle URLForResource:name withExtension:type subdirectory:@"www"];
}
- (void)sync:(AVPlayer *)player time:(double)t volume:(float)level {
    if (!player) return;
    player.volume = MIN(1.f,MAX(0.f,level / 100.f));
    double seconds = CMTimeGetSeconds(player.currentTime);
    if (fabs(seconds-t) > .14) [player seekToTime:CMTimeMakeWithSeconds(t, 600)
                                   toleranceBefore:kCMTimeZero toleranceAfter:kCMTimeZero];
    if (player.rate == 0) [player play];
}
- (void)userContentController:(WKUserContentController *)controller didReceiveScriptMessage:(WKScriptMessage *)message {
    if (!message.frameInfo.mainFrame) return;
    if ([message.name isEqualToString:@"impact"]) {
        if (![message.body isKindOfClass:NSNumber.class]) return;
        NSInteger level = [message.body integerValue];
        UIImpactFeedbackStyle style = level == 0 ? UIImpactFeedbackStyleLight :
            (level == 1 ? UIImpactFeedbackStyleMedium : UIImpactFeedbackStyleHeavy);
        [[[UIImpactFeedbackGenerator alloc] initWithStyle:style] impactOccurred];
        return;
    }
    if (![message.body isKindOfClass:NSDictionary.class]) return;
    NSDictionary *r = message.body;
    if ([r[@"cue"] isKindOfClass:NSString.class]) {
        NSURL *url = [self resource:[@"cue_" stringByAppendingString:r[@"cue"]] type:@"wav"];
        if (!url) return;
        self.cue = [[AVAudioPlayer alloc] initWithContentsOfURL:url error:nil];
        self.cue.volume = MIN(1.f, MAX(0.f,[r[@"volume"] floatValue]/100.f));
        [self.cue play];
        return;
    }
    NSString *stem = r[@"stem"];
    if (![stem isKindOfClass:NSString.class] || !([stem hasPrefix:@"film_"] || [stem hasPrefix:@"portrait_"])) return;
    if (![r[@"playing"] boolValue] || ![self.stem isEqualToString:stem]) {
        [self.effects pause];
        [self.voice pause];
        self.effects = nil;
        self.voice = nil;
        self.stem = nil;
        if (![r[@"playing"] boolValue]) return;
        self.stem = stem;
        NSURL *effects = [self resource:stem type:@"mp4"];
        NSURL *voice = [self resource:[@"voice_" stringByAppendingString:[stem substringFromIndex:5]] type:@"m4a"];
        if (effects && [r[@"effects"] floatValue]>0) self.effects = [AVPlayer playerWithURL:effects];
        if (voice && [r[@"voice"] floatValue]>0) self.voice = [AVPlayer playerWithURL:voice];
    }
    double t = [r[@"time"] doubleValue];
    [self sync:self.effects time:t volume:[r[@"effects"] floatValue]];
    [self sync:self.voice time:t volume:[r[@"voice"] floatValue]];
}
@end

static NSString *tableExchange(NSString *ip, NSString *message) {
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_port = htons(39175);
    address.sin_len = sizeof(address);
    if (inet_pton(AF_INET,ip.UTF8String,&address.sin_addr)!=1) return @"ERROR";
    uint32_t n=ntohl(address.sin_addr.s_addr);
    if (n>>24!=10 && n>>20!=0xac1 && n>>16!=0xc0a8) return @"ERROR";
    int fd=socket(AF_INET,SOCK_STREAM,0);
    if (fd<0) return @"ERROR";
    struct timeval timeout={2,0};
    int yes=1;
    setsockopt(fd,SOL_SOCKET,SO_NOSIGPIPE,&yes,sizeof(yes));
    setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout));
    setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof(timeout));
    NSData *request=[[message stringByAppendingString:@"\n"] dataUsingEncoding:NSASCIIStringEncoding];
    NSMutableData *reply=[NSMutableData data];
    if (!connect(fd,(struct sockaddr *)&address,sizeof(address)) &&
        send(fd,request.bytes,request.length,0)==(ssize_t)request.length) {
        char buffer[4096];
        ssize_t count;
        while ((count=recv(fd,buffer,sizeof(buffer),0))>0) {
            if (reply.length+count>800000) { [reply setLength:0]; break; }
            [reply appendBytes:buffer length:count];
        }
    }
    close(fd);
    return [[NSString alloc] initWithData:reply encoding:NSASCIIStringEncoding] ?: @"ERROR";
}
@interface TableHandler : NSObject <WKScriptMessageHandler>
@end
@implementation TableHandler
- (void)userContentController:(WKUserContentController *)controller didReceiveScriptMessage:(WKScriptMessage *)message {
    if (!message.frameInfo.mainFrame || ![message.body isKindOfClass:NSDictionary.class]) return;
    NSString *ip=message.body[@"ip"], *line=message.body[@"message"];
    if (![ip isKindOfClass:NSString.class] || ![line isKindOfClass:NSString.class] || line.length>128 ||
        [line rangeOfCharacterFromSet:[[NSCharacterSet characterSetWithCharactersInString:@"0123456789 -"] invertedSet]].location!=NSNotFound) return;
    WKWebView *web=message.webView;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0), ^{
        NSString *result=tableExchange(ip,line);
        NSData *json=[NSJSONSerialization dataWithJSONObject:@[result] options:0 error:nil];
        NSString *args=[[NSString alloc] initWithData:json encoding:NSUTF8StringEncoding];
        dispatch_async(dispatch_get_main_queue(), ^{
            [web evaluateJavaScript:[NSString stringWithFormat:@"window.lanReply(%@[0])",args] completionHandler:nil];
        });
    });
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
    [config.userContentController addScriptMessageHandler:[TableHandler new] name:@"table"];
    Mixer *mixer = [Mixer new];
    [config.userContentController addScriptMessageHandler:mixer name:@"mixer"];
    [config.userContentController addScriptMessageHandler:mixer name:@"impact"];
    NSNotificationCenter *events = NSNotificationCenter.defaultCenter;
    for (NSString *event in @[NSProcessInfoPowerStateDidChangeNotification,NSProcessInfoThermalStateDidChangeNotification,
                             UIApplicationDidBecomeActiveNotification])
        [events addObserver:self selector:@selector(powerChanged:) name:event object:nil];
    [events addObserver:self selector:@selector(audioChanged:) name:AVAudioSessionInterruptionNotification object:nil];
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
- (void)webView:(WKWebView *)web didFinishNavigation:(WKNavigation *)navigation {
    [self powerChanged:nil];
}
- (void)powerChanged:(NSNotification *)event {
    dispatch_async(dispatch_get_main_queue(), ^{
        NSProcessInfo *device = NSProcessInfo.processInfo;
        BOOL save = device.lowPowerModeEnabled || device.thermalState >= NSProcessInfoThermalStateSerious;
        NSArray *levels=@[@"Nominal",@"Fair",@"Serious",@"Critical"];
        NSString *label=levels[MIN((NSUInteger)device.thermalState,levels.count-1)];
        [(WKWebView *)self.view evaluateJavaScript:[NSString stringWithFormat:@"window.thermalLabel='%@'",label] completionHandler:nil];
        [(WKWebView *)self.view evaluateJavaScript:save ? @"window.powerState?.(true)" : @"window.powerState?.(false)" completionHandler:nil];
    });
}
- (void)audioChanged:(NSNotification *)event {
    BOOL paused = [event.userInfo[AVAudioSessionInterruptionTypeKey] unsignedIntegerValue] == AVAudioSessionInterruptionTypeBegan;
    dispatch_async(dispatch_get_main_queue(), ^{
        [(WKWebView *)self.view evaluateJavaScript:paused ? @"window.audioState?.(true)" : @"window.audioState?.(false)" completionHandler:nil];
    });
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
    NSMutableArray *keys = [@[@"media",@"medals",@"achievements",@"named0",@"named1",@"named2"] mutableCopy];
    for (NSString *slot in @[@"match",@"daily",@"training",@"restored",@"campaign0",@"campaign1",@"campaign2",
                              @"campaign3",@"campaign4",@"campaign5",@"campaign6",@"campaign7",@"campaign8",@"campaign9",@"campaign10",@"campaign11",@"weekly"]) {
        [keys addObject:slot];
        [keys addObject:[slot stringByAppendingString:@".bak"]];
    }
    for (NSString *key in keys) {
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
