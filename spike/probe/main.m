// THROWAWAY: runs the latency spike under launchd and records answers to the
// open questions of the design (section 9). The log is served on 127.0.0.1:27184.
#include <sys/socket.h>
#include <netinet/in.h>
#include <errno.h>
static int probe_accept(int s, struct sockaddr *a, socklen_t *n);
#define accept probe_accept
#define main spike_main
#include "../ios/main.m"
#undef main
#undef accept
#include <mach/mach.h>
#include <notify.h>
#include <objc/message.h>
#include <sys/sysctl.h>

extern int proc_pidpath(int pid, void *buffer, uint32_t size);
extern int proc_listallpids(void *buffer, int size);
extern int proc_pidinfo(int pid, int flavor, uint64_t arg, void *buffer, int size);
extern int proc_pidfdinfo(int pid, int fd, int flavor, void *buffer, int size);

extern int memorystatus_control(uint32_t command, int32_t pid, uint32_t flags, void *buffer, size_t size);

static NSMutableData *logData;
static void collect(int fd) {
    char buf[1024];
    for (ssize_t n; (n = read(fd, buf, sizeof buf)) > 0;)
        @synchronized (logData) { if (logData.length < 4 << 20) [logData appendBytes:buf length:n]; }
}

static void describe(const char *how, int pid) {
    char path[4096] = "";
    int r = proc_pidpath(pid, path, sizeof path);
    LOG("peer %s: pid %d path '%s' errno %d", how, pid, path, r > 0 ? 0 : errno);
}

// (a) TCP control block list. Record layouts are from xnu's in_pcb.h / socketvar.h.
static void peerBySysctl(uint16_t peerPort, uint16_t myPort) {
    size_t n = 0;
    if (sysctlbyname("net.inet.tcp.pcblist_n", NULL, &n, NULL, 0)) { LOG("peer sysctl: size errno %d", errno); return; }
    n += 65536;
    NSMutableData *d = [NSMutableData dataWithLength:n];
    if (sysctlbyname("net.inet.tcp.pcblist_n", d.mutableBytes, &n, NULL, 0)) { LOG("peer sysctl: read errno %d", errno); return; }
    const uint8_t *p = d.bytes;
    BOOL match = NO, found = NO;
    int records = 0;
    for (size_t i = *(uint32_t *)p; i + 8 <= n;) {
        uint32_t len = *(uint32_t *)(p + i), kind = *(uint32_t *)(p + i + 4);
        if (len < 8 || i + len > n || (kind == 0 && len == 24)) break;
        records++;
        if (kind == 0x10 && len >= 20)
            match = ntohs(*(uint16_t *)(p + i + 16)) == myPort && ntohs(*(uint16_t *)(p + i + 18)) == peerPort;
        else if (kind == 0x1 && match && len >= 76) {
            found = YES;
            LOG("peer socket owner uid %d", *(int32_t *)(p + i + 64));
            describe("sysctl last", *(int32_t *)(p + i + 68));
            describe("sysctl effective", *(int32_t *)(p + i + 72));
            match = NO;
        }
        i += (len + 7) & ~7u;
    }
    LOG("peer sysctl: %d records, %s", records, found ? "found" : "not found");
}

// (b) walk every process's sockets.
static void peerByProc(uint16_t peerPort, uint16_t myPort) {
    int pids[4096], count = proc_listallpids(pids, sizeof pids), denied = 0;
    BOOL found = NO;
    for (int i = 0; i < count; i++) {
        struct { int32_t fd; uint32_t type; } fds[2048];
        int n = proc_pidinfo(pids[i], 1 /*PROC_PIDLISTFDS*/, 0, fds, sizeof fds);
        if (n <= 0) { denied++; continue; }
        for (int j = 0; j < n / (int)sizeof fds[0]; j++) {
            if (fds[j].type != 2 /*socket*/) continue;
            uint8_t info[1024] = {0};
            if (proc_pidfdinfo(pids[i], fds[j].fd, 3 /*PROC_PIDFDSOCKETINFO*/, info, 792) < 272) continue;
            if (*(int32_t *)(info + 256) != 2 /*TCP*/) continue;
            if (ntohs(*(uint16_t *)(info + 264)) == myPort && ntohs(*(uint16_t *)(info + 268)) == peerPort) {
                found = YES;
                describe("proc", pids[i]);
            }
        }
    }
    LOG("peer proc: %d processes, %d unreadable, %s", count, denied, found ? "found" : "not found");
}

static int probe_accept(int s, struct sockaddr *a, socklen_t *n) {
    int fd = accept(s, a, n);
    struct sockaddr_in peer, me;
    socklen_t len = sizeof peer;
    if (fd >= 0 && !getpeername(fd, (void *)&peer, &len) && (len = sizeof me, !getsockname(fd, (void *)&me, &len))) {
        uint64_t t = nowUs();
        peerBySysctl(ntohs(peer.sin_port), ntohs(me.sin_port));
        uint64_t t2 = nowUs();
        peerByProc(ntohs(peer.sin_port), ntohs(me.sin_port));
        LOG("peer cost: sysctl %llu us, proc %llu us", t2 - t, nowUs() - t2);
    }
    return fd;
}

// Are other processes' sockets reported with real pids, or is pid 0 just what we are shown?
static void surveySockets(void) {
    size_t n = 0;
    if (sysctlbyname("net.inet.tcp.pcblist_n", NULL, &n, NULL, 0)) return;
    n += 65536;
    NSMutableData *d = [NSMutableData dataWithLength:n];
    if (sysctlbyname("net.inet.tcp.pcblist_n", d.mutableBytes, &n, NULL, 0)) return;
    const uint8_t *p = d.bytes;
    int lport = 0, fport = 0;
    for (size_t i = *(uint32_t *)p; i + 8 <= n;) {
        uint32_t len = *(uint32_t *)(p + i), kind = *(uint32_t *)(p + i + 4);
        if (len < 8 || i + len > n || (kind == 0 && len == 24)) break;
        if (kind == 0x10 && len >= 20) {
            fport = ntohs(*(uint16_t *)(p + i + 16));
            lport = ntohs(*(uint16_t *)(p + i + 18));
        } else if (kind == 0x1 && len >= 76) {
            int pid = *(int32_t *)(p + i + 68);
            char path[4096] = "";
            proc_pidpath(pid, path, sizeof path);
            const char *name = strrchr(path, '/');
            LOG("socket %d->%d uid %d pid %d effective %d %s", lport, fport, *(int32_t *)(p + i + 64), pid,
                *(int32_t *)(p + i + 72), name ? name + 1 : "?");
        }
        i += (len + 7) & ~7u;
    }
}

// A connection from an ordinary process: must be told apart from one that came over USB.
static void connectToSelf(void) {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a = { .sin_len = sizeof a, .sin_family = AF_INET, .sin_port = htons(27183),
                             .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    LOG("self connect (my pid %d): %d", getpid(), connect(s, (void *)&a, sizeof a));
    sleep(1);
    close(s);
}

// Virtual USB keyboard: iOS gives it a layout, which bare key events do not have.
static CFTypeRef keyboard;
static int (*handleReport)(CFTypeRef, const uint8_t *, CFIndex);
static void createKeyboard(void) {
    static const uint8_t descriptor[] = {
        0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01,
        0x95, 0x08, 0x81, 0x02, 0x95, 0x01, 0x75, 0x08, 0x81, 0x01, 0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x26, 0xFF,
        0x00, 0x05, 0x07, 0x19, 0x00, 0x2A, 0xFF, 0x00, 0x81, 0x00, 0xC0 };
    CFTypeRef (*create)(CFAllocatorRef, CFDictionaryRef) = dlsym(RTLD_DEFAULT, "IOHIDUserDeviceCreate");
    handleReport = dlsym(RTLD_DEFAULT, "IOHIDUserDeviceHandleReport");
    if (!create || !handleReport) { LOG("keyboard: symbols missing"); return; }
    NSDictionary *props = @{ @"ReportDescriptor": [NSData dataWithBytes:descriptor length:sizeof descriptor],
                             @"VendorID": @0x1209, @"ProductID": @0x0001, @"Product": @"iosmirror keyboard",
                             @"Transport": @"USB", @"PrimaryUsagePage": @1, @"PrimaryUsage": @6, @"CountryCode": @0 };
    keyboard = create(NULL, (__bridge CFDictionaryRef)props);
    LOG("keyboard: %s", keyboard ? "created" : "refused");
}
static void pressKey(uint8_t modifiers, uint8_t usage) {
    if (!keyboard) return;
    const uint8_t down[8] = { modifiers, 0, usage }, up[8] = {0};
    int a = handleReport(keyboard, down, 8);
    usleep(40000);
    int b = handleReport(keyboard, up, 8);
    LOG("keyboard: %02x %02x result %x %x", modifiers, usage, a, b);
}

// Port 27185, pairs of bytes: ff 01 create keyboard, ff 02 remove it, ff 03 socket checks, else modifiers + usage.
static void serveCommands(void) {
    int s = socket(AF_INET, SOCK_STREAM, 0), one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in a = { .sin_len = sizeof a, .sin_family = AF_INET, .sin_port = htons(27185),
                             .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    if (bind(s, (void *)&a, sizeof a) || listen(s, 4)) { LOG("command port errno %d", errno); return; }
    for (;;) {
        int fd = accept(s, NULL, NULL);
        uint8_t c[2];
        while (fd >= 0 && recv(fd, c, 2, MSG_WAITALL) == 2) {
            if (c[0] != 0xFF) pressKey(c[0], c[1]);
            else if (c[1] == 1) createKeyboard();
            else if (c[1] == 2 && keyboard) { CFRelease(keyboard); keyboard = NULL; LOG("keyboard: removed"); }
            else if (c[1] == 3) { connectToSelf(); surveySockets(); }
        }
        if (fd >= 0) close(fd);
    }
}

static void serveLog(void) {
    int s = socket(AF_INET, SOCK_STREAM, 0), one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in a = { .sin_len = sizeof a, .sin_family = AF_INET, .sin_port = htons(27184),
                             .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    if (bind(s, (void *)&a, sizeof a) || listen(s, 4)) { LOG("log port errno %d", errno); return; }
    for (;;) {
        int fd = accept(s, NULL, NULL);
        if (fd < 0) continue;
        NSData *d;
        @synchronized (logData) { d = [logData copy]; }
        writeAll(fd, d.bytes, d.length);
        close(fd);
    }
}

static void watchOrientation(void) {
    dlopen("/System/Library/PrivateFrameworks/FrontBoardServices.framework/FrontBoardServices", RTLD_NOW);
    Class c = NSClassFromString(@"FBSOrientationObserver");
    if (!c) { LOG("orientation: class missing"); return; }
    static id observer;
    observer = [c new];
    long (*get)(id, SEL) = (void *)objc_msgSend;
    LOG("orientation: observer %s, now %ld", observer ? "ok" : "nil", get(observer, NSSelectorFromString(@"activeInterfaceOrientation")));
    void (^handler)(id) = ^(id update) {
        LOG("orientation: at %s update %ld", NSDate.date.description.UTF8String, get(update, NSSelectorFromString(@"orientation")));
    };
    ((void (*)(id, SEL, id))objc_msgSend)(observer, NSSelectorFromString(@"setHandler:"), handler);
}

static void watchScreen(void) {
    int token;
    uint32_t r = notify_register_dispatch("com.apple.springboard.hasBlankedScreen", &token, dispatch_get_main_queue(), ^(int t) {
        uint64_t v = 99;
        notify_get_state(t, &v);
        LOG("screen: blanked %llu", v);
    });
    uint64_t v = 99;
    notify_get_state(token, &v);
    LOG("screen: register %u, blanked now %llu", r, v);
}

int main(int argc, char **argv) {
    @autoreleasepool {
        logData = [NSMutableData data];
        int p[2];
        pipe(p);
        dup2(p[1], 2);
        setvbuf(stderr, NULL, _IOLBF, 0);
        int logPipe = p[0];
        [NSThread detachNewThreadWithBlock:^{ collect(logPipe); }];
        [NSThread detachNewThreadWithBlock:^{ serveLog(); }];
        [NSThread detachNewThreadWithBlock:^{ serveCommands(); }];
        LOG("start: pid %d uid %d at %s", getpid(), getuid(), NSDate.date.description.UTF8String);
        // launchd gives unknown daemons a few MB; the screen buffers alone need more.
        int limited = memorystatus_control(6 /*SET_JETSAM_TASK_LIMIT*/, getpid(), 256 /*MB*/, NULL, 0);
        LOG("memory limit: result %d errno %d", limited, limited ? errno : 0);
        if (limited) { // stay small so that the log can still be read
            [NSRunLoop.mainRunLoop addPort:[NSPort port] forMode:NSDefaultRunLoopMode];
            [NSRunLoop.mainRunLoop run];
        }
        watchOrientation();
        watchScreen();
        dispatch_source_t timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
        dispatch_source_set_timer(timer, DISPATCH_TIME_NOW, 10 * NSEC_PER_SEC, NSEC_PER_SEC);
        uint64_t began = nowUs();
        dispatch_source_set_event_handler(timer, ^{
            task_vm_info_data_t info;
            mach_msg_type_number_t n = TASK_VM_INFO_COUNT;
            task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&info, &n);
            LOG("memory: %.1f MB after %llu s", info.phys_footprint / 1e6, (nowUs() - began) / 1000000);
        });
        dispatch_resume(timer);
        return spike_main(argc, argv);
    }
}
