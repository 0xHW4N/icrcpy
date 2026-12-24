// THROWAWAY latency spike: screen -> H.264 over TCP, touch/key input back.
// Listens on 127.0.0.1 only, so it is reachable through USB (usbmux) but not Wi-Fi.
#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <VideoToolbox/VideoToolbox.h>
#import <IOSurface/IOSurfaceRef.h>
#include <arpa/inet.h>
#include <dlfcn.h>
#include <mach/mach_time.h>
#include <netinet/tcp.h>
#include <stdatomic.h>
#include <sys/socket.h>

#define PORT 27183
#define WINDOW 3        // frames captured but not yet acknowledged by the PC
#define SURFACES 6      // must exceed WINDOW
#define LOG(...) do { fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } while (0)

// ---- wire format (little endian, both ends) ----
typedef struct __attribute__((packed)) {
    uint32_t size, captureUs, encodeUs, key;
    uint64_t startUs;
} FrameHeader;
typedef struct __attribute__((packed)) {
    uint32_t action, seq;
    union { float f[2]; uint32_t u[2]; } v;
} Control;
typedef struct __attribute__((packed)) { uint32_t seq, action; uint64_t us; } Reply;
enum { ACT_DOWN, ACT_MOVE, ACT_UP, ACT_KEY_DOWN, ACT_KEY_UP, ACT_PING };

static uint64_t nowUs(void) {
    static mach_timebase_info_data_t tb;
    if (!tb.denom) mach_timebase_info(&tb);
    return mach_absolute_time() * tb.numer / tb.denom / 1000;
}
static BOOL readAll(int fd, void *p, size_t n) {
    for (char *c = p; n;) { ssize_t r = recv(fd, c, n, 0); if (r <= 0) return NO; c += r; n -= r; }
    return YES;
}
static BOOL writeAll(int fd, const void *p, size_t n) {
    for (const char *c = p; n;) { ssize_t r = send(fd, c, n, 0); if (r <= 0) return NO; c += r; n -= r; }
    return YES;
}
static void *sym(const char *name) {
    void *p = dlsym(RTLD_DEFAULT, name);
    if (!p) { LOG("missing symbol: %s", name); exit(2); }
    return p;
}

// ---- input ----
typedef CFTypeRef HIDEvent;
static CFTypeRef hidClient;
static CFTypeRef (*hidClientCreate)(CFAllocatorRef);
static void (*hidDispatch)(CFTypeRef, HIDEvent);
static void (*hidSetSender)(HIDEvent, uint64_t);
static void (*hidSetInt)(HIDEvent, uint32_t, CFIndex);
static void (*hidSetFloat)(HIDEvent, uint32_t, double);
static void (*hidAppend)(HIDEvent, HIDEvent, uint32_t);
static HIDEvent (*hidDigitizer)(CFAllocatorRef, uint64_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                                double, double, double, double, double, Boolean, Boolean, uint32_t);
static HIDEvent (*hidFinger)(CFAllocatorRef, uint64_t, uint32_t, uint32_t, uint32_t,
                             double, double, double, double, double, Boolean, Boolean, uint32_t);
static HIDEvent (*hidKeyboard)(CFAllocatorRef, uint64_t, uint32_t, uint32_t, Boolean, uint32_t);

static void inputInit(void) {
    dlopen("/System/Library/Frameworks/IOKit.framework/IOKit", RTLD_NOW);
    hidClientCreate = sym("IOHIDEventSystemClientCreate");
    hidDispatch = sym("IOHIDEventSystemClientDispatchEvent");
    hidSetSender = sym("IOHIDEventSetSenderID");
    hidSetInt = sym("IOHIDEventSetIntegerValue");
    hidSetFloat = sym("IOHIDEventSetFloatValue");
    hidAppend = sym("IOHIDEventAppendEvent");
    hidDigitizer = sym("IOHIDEventCreateDigitizerEvent");
    hidFinger = sym("IOHIDEventCreateDigitizerFingerEvent");
    hidKeyboard = sym("IOHIDEventCreateKeyboardEvent");
    hidClient = hidClientCreate(kCFAllocatorDefault);
    if (!hidClient) LOG("WARNING: no HID client, input will not work");
}
static void hidSend(HIDEvent e) {
    if (hidClient) { hidSetSender(e, 0x8000000817319371ULL); hidDispatch(hidClient, e); }
    CFRelease(e);
}
static void touch(uint32_t action, double x, double y) {
    // mask bits: touch 0x2, position 0x4, identity 0x20, attribute 0x40
    uint32_t mask = action == ACT_MOVE ? (0x4 | 0x40) : (0x2 | 0x20);
    Boolean on = action != ACT_UP;
    uint64_t t = mach_absolute_time();
    HIDEvent hand = hidDigitizer(NULL, t, 3 /*hand*/, 0, 0, mask, 0, 0, 0, 0, 0, 0, on, on, 0);
    hidSetInt(hand, 0x4 /*built in*/, 1);
    hidSetInt(hand, 0xB0019 /*display integrated*/, 1);
    HIDEvent finger = hidFinger(NULL, t, 2, 2, mask, x, y, 0, 0, 90, on, on, 0);
    hidSetFloat(finger, 0xB0014, on ? 5 : 0);
    hidSetFloat(finger, 0xB0015, on ? 5 : 0);
    hidAppend(hand, finger, 0);
    CFRelease(finger);
    hidSend(hand);
}
static void controlLoop(int fd) {
    Control c;
    BOOL down = NO;
    float x = 0, y = 0;
    while (readAll(fd, &c, sizeof c)) {
        Reply r = { c.seq, c.action, nowUs() };
        if (c.action <= ACT_UP) {
            x = fminf(fmaxf(c.v.f[0], 0), 1);
            y = fminf(fmaxf(c.v.f[1], 0), 1);
            touch(c.action, x, y);
            down = c.action != ACT_UP;
        } else if (c.action == ACT_KEY_DOWN || c.action == ACT_KEY_UP) {
            hidSend(hidKeyboard(NULL, mach_absolute_time(), c.v.u[0], c.v.u[1], c.action == ACT_KEY_DOWN, 0));
        }
        if ((c.action == ACT_DOWN || c.action == ACT_PING) && !writeAll(fd, &r, sizeof r)) break;
    }
    if (down) touch(ACT_UP, x, y); // never leave a finger stuck on the screen
    close(fd);
    LOG("control disconnected");
}

// ---- video ----
@interface Viewer : NSObject { @public int fd; atomic_int inflight; atomic_bool dead, wantKey; }
@end
@implementation Viewer
- (void)dealloc { close(fd); }
@end

static Viewer *viewer; // guarded by the main queue
static dispatch_queue_t sendQueue;

static NSData *annexB(CMSampleBufferRef sb, BOOL key) {
    static const uint8_t sc[4] = {0, 0, 0, 1};
    NSMutableData *out = [NSMutableData data];
    if (key) {
        CMFormatDescriptionRef fmt = CMSampleBufferGetFormatDescription(sb);
        size_t count = 0;
        CMVideoFormatDescriptionGetH264ParameterSetAtIndex(fmt, 0, NULL, NULL, &count, NULL);
        for (size_t i = 0; i < count; i++) {
            const uint8_t *p; size_t n;
            if (CMVideoFormatDescriptionGetH264ParameterSetAtIndex(fmt, i, &p, &n, NULL, NULL)) continue;
            [out appendBytes:sc length:4];
            [out appendBytes:p length:n];
        }
    }
    CMBlockBufferRef bb = CMSampleBufferGetDataBuffer(sb);
    size_t total = CMBlockBufferGetDataLength(bb);
    NSMutableData *raw = [NSMutableData dataWithLength:total];
    CMBlockBufferCopyDataBytes(bb, 0, total, raw.mutableBytes);
    const uint8_t *p = raw.bytes;
    for (size_t i = 0; i + 4 <= total;) {
        uint32_t n = OSReadBigInt32(p, i);
        if (n > total - i - 4) break;
        [out appendBytes:sc length:4];
        [out appendBytes:p + i + 4 length:n];
        i += 4 + (size_t)n;
    }
    return out;
}

@interface Streamer : NSObject {
    CVPixelBufferRef buffers[SURFACES];
    VTCompressionSessionRef enc;
    CFIndex lastDirty;
    int next;
    int64_t frameNo;
    void (*render)(uint32_t, CFStringRef, IOSurfaceRef, int, int);
    CFIndex (*dirty)(void *);
}
@end
@implementation Streamer
- (void)set:(CFStringRef)k to:(id)v {
    OSStatus s = VTSessionSetProperty(enc, k, (__bridge CFTypeRef)v);
    if (s) LOG("encoder rejected %s (%d)", [(__bridge NSString *)k UTF8String], (int)s);
}
- (instancetype)initWithWidth:(int)w height:(int)h fps:(int)fps mbps:(int)mbps {
    self = [super init];
    render = sym("CARenderServerRenderDisplay");
    dirty = sym("CARenderServerGetDirtyFrameCount");
    for (int i = 0; i < SURFACES; i++) {
        size_t row = IOSurfaceAlignProperty(kIOSurfaceBytesPerRow, w * 4);
        IOSurfaceRef s = IOSurfaceCreate((__bridge CFDictionaryRef)@{
            (id)kIOSurfaceWidth: @(w), (id)kIOSurfaceHeight: @(h), (id)kIOSurfaceBytesPerElement: @4,
            (id)kIOSurfaceBytesPerRow: @(row), (id)kIOSurfaceAllocSize: @(row * h),
            (id)kIOSurfacePixelFormat: @(kCVPixelFormatType_32BGRA) });
        if (!s || CVPixelBufferCreateWithIOSurface(NULL, s, NULL, &buffers[i])) { LOG("surface failed"); exit(3); }
        CFRelease(s);
    }
    NSDictionary *lowLatency = @{ (id)kVTVideoEncoderSpecification_EnableLowLatencyRateControl: @YES };
    OSStatus st = VTCompressionSessionCreate(NULL, w, h, kCMVideoCodecType_H264,
        (__bridge CFDictionaryRef)lowLatency, NULL, NULL, NULL, NULL, &enc);
    LOG("low-latency encoder: %s", st ? "unavailable, using normal mode" : "yes");
    if (st) st = VTCompressionSessionCreate(NULL, w, h, kCMVideoCodecType_H264, NULL, NULL, NULL, NULL, NULL, &enc);
    if (st) { LOG("no H.264 encoder (%d)", (int)st); exit(4); }
    [self set:kVTCompressionPropertyKey_RealTime to:@YES];
    [self set:kVTCompressionPropertyKey_AllowFrameReordering to:@NO];
    [self set:kVTCompressionPropertyKey_ProfileLevel to:(id)kVTProfileLevel_H264_High_AutoLevel];
    [self set:kVTCompressionPropertyKey_ExpectedFrameRate to:@(fps)];
    [self set:kVTCompressionPropertyKey_AverageBitRate to:@(mbps * 1000000)];
    [self set:kVTCompressionPropertyKey_MaxKeyFrameInterval to:@(fps * 60)];
    [self set:kVTCompressionPropertyKey_ColorPrimaries to:(id)kCVImageBufferColorPrimaries_ITU_R_709_2];
    [self set:kVTCompressionPropertyKey_TransferFunction to:(id)kCVImageBufferTransferFunction_ITU_R_709_2];
    [self set:kVTCompressionPropertyKey_YCbCrMatrix to:(id)kCVImageBufferYCbCrMatrix_ITU_R_709_2];
    VTCompressionSessionPrepareToEncodeFrames(enc);
    return self;
}
- (void)tick:(CADisplayLink *)link {
    Viewer *v = viewer;
    if (!v) return;
    if (atomic_load(&v->dead)) { viewer = nil; return; }
    CFIndex d = dirty(NULL);
    BOOL wantKey = atomic_load(&v->wantKey);
    if (d == lastDirty && !wantKey) return;
    // PC is behind: skip before encoding, so nothing queues and no reference frame is lost.
    if (atomic_load(&v->inflight) >= WINDOW) return;
    lastDirty = d;
    atomic_store(&v->wantKey, false);
    atomic_fetch_add(&v->inflight, 1);

    CVPixelBufferRef pb = buffers[next];
    next = (next + 1) % SURFACES;
    uint64_t t0 = nowUs();
    render(0, CFSTR("LCD"), CVPixelBufferGetIOSurface(pb), 0, 0);
    uint64_t t1 = nowUs();
    NSDictionary *opt = wantKey ? @{ (id)kVTEncodeFrameOptionKey_ForceKeyFrame: @YES } : nil;
    OSStatus st = VTCompressionSessionEncodeFrameWithOutputHandler(enc, pb, CMTimeMake(frameNo++, 60),
        kCMTimeInvalid, (__bridge CFDictionaryRef)opt, NULL,
        ^(OSStatus status, VTEncodeInfoFlags flags, CMSampleBufferRef sb) {
            if (status || !sb || (flags & kVTEncodeInfo_FrameDropped)) {
                atomic_fetch_sub(&v->inflight, 1);
                if (wantKey) atomic_store(&v->wantKey, true);
                if (status) LOG("encode error %d", (int)status);
                return;
            }
            CFArrayRef a = CMSampleBufferGetSampleAttachmentsArray(sb, false);
            BOOL key = !a || !CFDictionaryContainsKey(CFArrayGetValueAtIndex(a, 0), kCMSampleAttachmentKey_NotSync);
            NSData *data = annexB(sb, key);
            FrameHeader h = { (uint32_t)data.length, (uint32_t)(t1 - t0), (uint32_t)(nowUs() - t1), key, t0 };
            dispatch_async(sendQueue, ^{
                if (!writeAll(v->fd, &h, sizeof h) || !writeAll(v->fd, data.bytes, data.length))
                    atomic_store(&v->dead, true);
            });
        });
    if (st) {
        LOG("encode call failed %d", (int)st);
        atomic_fetch_sub(&v->inflight, 1);
        atomic_store(&v->wantKey, true);
    }
}
@end

static void serve(int w, int h) {
    int s = socket(AF_INET, SOCK_STREAM, 0), one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in a = { .sin_len = sizeof a, .sin_family = AF_INET, .sin_port = htons(PORT),
                             .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    if (bind(s, (void *)&a, sizeof a) || listen(s, 4)) { perror("listen"); exit(1); }
    LOG("ready on 127.0.0.1:%d (%dx%d)", PORT, w, h);
    for (;;) {
        int fd = accept(s, NULL, NULL);
        if (fd < 0) continue;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE, 0), ^{
            char kind;
            if (!readAll(fd, &kind, 1)) { close(fd); return; }
            LOG("%s connected", kind == 'V' ? "video" : "control");
            if (kind == 'C') { controlLoop(fd); return; }
            if (kind != 'V') { close(fd); return; }
            uint32_t size[2] = { (uint32_t)w, (uint32_t)h };
            Viewer *v = [Viewer new];
            v->fd = fd;
            atomic_store(&v->wantKey, true);
            if (!writeAll(fd, size, sizeof size)) return;
            dispatch_async(dispatch_get_main_queue(), ^{ viewer = v; });
            char ack;
            while (readAll(fd, &ack, 1)) atomic_fetch_sub(&v->inflight, 1);
            atomic_store(&v->dead, true);
            LOG("video disconnected");
        });
    }
}

@interface CADisplay : NSObject
+ (instancetype)mainDisplay;
- (CGRect)bounds;
@end

int main(int argc, char **argv) {
    @autoreleasepool {
        signal(SIGPIPE, SIG_IGN);
        int fps = argc > 1 ? atoi(argv[1]) : 60, mbps = argc > 2 ? atoi(argv[2]) : 12;
        CGRect b = [[NSClassFromString(@"CADisplay") mainDisplay] bounds];
        int w = (int)b.size.width, h = (int)b.size.height;
        if (w <= 0 || h <= 0 || fps <= 0 || mbps <= 0) { LOG("bad display size or arguments"); return 1; }
        inputInit();
        sendQueue = dispatch_queue_create("send", dispatch_queue_attr_make_with_qos_class(NULL, QOS_CLASS_USER_INTERACTIVE, 0));
        Streamer *st = [[Streamer alloc] initWithWidth:w height:h fps:fps mbps:mbps];
        CADisplayLink *link = [CADisplayLink displayLinkWithTarget:st selector:@selector(tick:)];
        link.preferredFramesPerSecond = fps;
        [link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
        [NSThread detachNewThreadWithBlock:^{ serve(w, h); }];
        [NSRunLoop.mainRunLoop run];
    }
    return 0;
}
