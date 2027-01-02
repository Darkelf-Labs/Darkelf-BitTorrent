// SPDX-License-Identifier: LGPL-3.0-only
#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>
#import <PDFKit/PDFKit.h>
#include "rss_webpage.hpp"
#include <utility>

// All WebKit callbacks and Qt UI calls run on the main thread. The deadline
// owns the delegate until completion, even though WKWebView holds it weakly.
@interface DarkelfPageCapture : NSObject <WKNavigationDelegate> {
    WKWebView *view;
    darkelf::rss::CaptureResult callback;
    NSUInteger samples, stable;
    CGFloat previousHeight;
    BOOL started, resized, fixture;
    PDFDocument *pages;
    NSUInteger totalBytes;
}
@property(nonatomic,copy) NSString *wikiHost;
@property(nonatomic,copy) NSString *credits;
- (void)cancel;
- (void)start:(NSURL *)source completion:(darkelf::rss::CaptureResult)done;
@end

@implementation DarkelfPageCapture
- (void)cancel {
    callback = {};
    view.navigationDelegate = nil;
    [view stopLoading];
    view = nil;
    pages = nil;
}
- (void)finish:(NSData *)data error:(NSString *)reason direct:(BOOL)direct {
    if (!callback) return;
    auto done = std::exchange(callback, darkelf::rss::CaptureResult{});
    view.navigationDelegate = nil;
    [view stopLoading];
    view = nil;
    pages = nil;
    QByteArray bytes;
    if (data.length > 64 * 1024 * 1024) reason = @"Rendered PDF exceeds 64 MB.";
    else if (data) {
        bytes = QByteArray::fromNSData(data);
        if (!bytes.startsWith("%PDF-") || !bytes.right(1024).contains("%%EOF")) {
            bytes.clear();
            reason = @"WebKit returned an incomplete PDF.";
        }
    }
    done(bytes, reason ? QString::fromNSString(reason) : QString(), direct);
}
- (void)fail:(NSString *)message {
    [self finish:nil error:message direct:NO];
}
- (void)start:(NSURL *)source completion:(darkelf::rss::CaptureResult)done {
    callback = std::move(done);
    WKWebViewConfiguration *config = [WKWebViewConfiguration new];
    config.websiteDataStore = [WKWebsiteDataStore nonPersistentDataStore];
    config.preferences.javaScriptCanOpenWindowsAutomatically = NO;
    config.mediaTypesRequiringUserActionForPlayback = WKAudiovisualMediaTypeAll;
    view = [[WKWebView alloc] initWithFrame:NSMakeRect(0,0,1280,900) configuration:config];
    view.navigationDelegate = self;
    if (self.wikiHost) view.customUserAgent = @"DarkelfBitTorrent/0.1.7 (https://github.com/Darkelf-Labs/Darkelf-BitTorrent) AppleWebKit/605.1.15";
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 60LL*NSEC_PER_SEC),dispatch_get_main_queue(),^{
        [self fail:@"Page capture timed out."];
    });
#ifdef DARKELF_WEBPAGE_TEST
    if (!source) {
        fixture = YES;
        [view loadHTMLString:@"<style>body{margin:0;background:#eef}#mw-content-text{height:15400px}</style>"
              @"<div id='mw-content-text'>Top of page</div><footer id='f'>Bottom</footer>"
              @"<script>document.getElementById('f').innerText='Rendered footer';</script>" baseURL:nil];
        return;
    }
#endif
    [view loadRequest:[NSURLRequest requestWithURL:source]];
}
- (void)webView:(WKWebView *)web decidePolicyForNavigationAction:(WKNavigationAction *)action
 decisionHandler:(void (^)(WKNavigationActionPolicy))decision {
    NSURL *url = action.request.URL;
    BOOL allowed = [url.scheme.lowercaseString isEqualToString:@"https"] && url.host.length && !url.user && !url.password;
    if (self.wikiHost && action.targetFrame.mainFrame && ![url.host isEqualToString:self.wikiHost]) allowed = NO;
    if (fixture && [url.absoluteString isEqualToString:@"about:blank"]) allowed = YES;
    if (!action.targetFrame || !allowed || (started && action.targetFrame.mainFrame)) {
        decision(WKNavigationActionPolicyCancel);
        if (action.targetFrame.mainFrame && !started) [self fail:@"Page blocked an HTTPS-only capture."];
        return;
    }
    decision(WKNavigationActionPolicyAllow);
}
- (void)webView:(WKWebView *)web decidePolicyForNavigationResponse:(WKNavigationResponse *)response
 decisionHandler:(void (^)(WKNavigationResponsePolicy))decision {
    if (response.forMainFrame && !fixture) {
        NSHTTPURLResponse *http = (NSHTTPURLResponse *)response.response;
        if (![http isKindOfClass:NSHTTPURLResponse.class] || http.statusCode != 200) {
            decision(WKNavigationResponsePolicyCancel);
            [self fail:@"Publisher did not return an accessible page."];
            return;
        }
        NSString *mime = http.MIMEType.lowercaseString;
        if ([mime isEqualToString:@"application/pdf"] || [mime isEqualToString:@"application/octet-stream"]) {
            decision(WKNavigationResponsePolicyCancel);
            [self finish:nil error:nil direct:YES];
            return;
        }
        if (!response.canShowMIMEType) {
            decision(WKNavigationResponsePolicyCancel);
            [self fail:@"Unsupported page type."];
            return;
        }
    }
    decision(WKNavigationResponsePolicyAllow);
}
- (void)webView:(WKWebView *)web didFailNavigation:(WKNavigation *)nav withError:(NSError *)error {
    if (!started) [self fail:error.localizedDescription];
}
- (void)webView:(WKWebView *)web didFailProvisionalNavigation:(WKNavigation *)nav withError:(NSError *)error {
    if (!started) [self fail:error.localizedDescription];
}
- (void)webViewWebContentProcessDidTerminate:(WKWebView *)web {
    [self fail:@"Web content process stopped."];
}
// Use adjacent page rectangles for long articles so no PDF page
// exceeds the common 14,400 point reader limit. Keep the original scale.
- (void)captureFrom:(CGFloat)top {
    if (!view) return;
    const CGFloat captureLimit = top + 12000;
    const CGFloat viewHeight = view.bounds.size.height;
    CGFloat bottom = captureLimit < viewHeight ? captureLimit : viewHeight;
    WKPDFConfiguration *pdf = [WKPDFConfiguration new];
    pdf.rect = CGRectMake(0, top, view.bounds.size.width, bottom-top);
    [view createPDFWithConfiguration:pdf completionHandler:^(NSData *data,NSError *err) {
        if (!self->view) return;
        if (err || !data.length) { [self fail:(err.localizedDescription ? err.localizedDescription : @"PDF capture failed.")]; return; }
        self->totalBytes += data.length;
        if (self->totalBytes > 64 * 1024 * 1024) { [self fail:@"Rendered PDF exceeds 64 MB."]; return; }
        if (top == 0 && bottom >= self->view.bounds.size.height) {
            [self finish:data error:nil direct:NO]; return;
        }
        PDFDocument *chunk = [[PDFDocument alloc] initWithData:data];
        if (!chunk.pageCount) { [self fail:@"Cannot read a rendered PDF section."]; return; }
        if (!self->pages) self->pages = [PDFDocument new];
        for (NSUInteger i=0; i<chunk.pageCount; ++i) {
            PDFPage *page = [chunk pageAtIndex:i];
            [self->pages insertPage:[page copy] atIndex:self->pages.pageCount];
        }
        if (bottom < self->view.bounds.size.height) [self captureFrom:bottom];
        else {
            NSData *result = self->pages.dataRepresentation;
            if (result.length) [self finish:result error:nil direct:NO];
            else [self fail:@"Unable to assemble the full PDF."];
        }
    }];
}
- (void)measure {
    if (!view) return;
    NSString *script = @"(() => {const images=Array.from(document.images);"
        @"for(const i of images) if(i.loading==='lazy') i.loading='eager';"
        @"return [Math.max(document.documentElement.scrollHeight,document.body?.scrollHeight||0),"
        @"images.every(i=>i.complete) && document.fonts.status==='loaded'];})()";
    [view evaluateJavaScript:script inFrame:nil inContentWorld:WKContentWorld.defaultClientWorld
         completionHandler:^(id result, NSError *error) {
        if (!self->view) return;
        if (error || ![result isKindOfClass:NSArray.class] || [result count]!=2) {
            [self fail:@"Could not measure webpage."];
            return;
        }
        NSArray *values = result;
        CGFloat height = [values[0] doubleValue];
        if (height < 1 || height > (self.credits ? 240000 : 60000)) {
            [self fail:@"Page is empty or too tall for PDF capture."];
            return;
        }
        self->stable = height == self->previousHeight ? self->stable+1 : 0;
        self->previousHeight = height;
        ++self->samples;
        if ((self->stable>=3 && [values[1] boolValue]) || self->samples>=24) {
            if (!self->resized || height > self->view.bounds.size.height) {
                if (self->samples>=30) { [self fail:@"Page keeps expanding. Capture stopped."]; return; }
                self->resized = YES;
                self->stable = 0;
                [self->view setFrameSize:NSMakeSize(1280,height)];
            } else {
                [self captureFrom:0];
                return;
            }
        }
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 350LL*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
            [self measure];
        });
    }];
}
- (void)webView:(WKWebView *)web didFinishNavigation:(WKNavigation *)nav {
    if (started) return;
    started = YES;
    if (!self.credits) { [self measure]; return; }
    // Pass attribution as data. Only expand article sections, never fetch
    // linked pages or alter the text of the original article.
    NSString *prepare = @"const article=document.querySelector('#mw-content-text, .mw-parser-output');"
        @"if(!article) return false;"
        @"article.querySelectorAll('details').forEach(d=>d.open=true);"
        @"const footer=document.createElement('div');footer.textContent=credit;"
        @"footer.style.cssText='display:block;clear:both;white-space:pre-wrap;padding:24px;background:white;color:black;font:16px sans-serif;direction:ltr';"
        @"document.body.appendChild(footer);return true;";
    [web callAsyncJavaScript:prepare arguments:@{@"credit": self.credits} inFrame:nil
        inContentWorld:WKContentWorld.defaultClientWorld completionHandler:^(id ok,NSError *err) {
            if (err || ![ok boolValue]) [self fail:@"Wikipedia article content could not be loaded."];
            else [self measure];
        }];
}
@end

namespace darkelf::rss {
std::function<void()> captureWikipedia(const QUrl &url, qint64 pageId, CaptureResult done) {
    if (@available(macOS 11.0, *)) {
        DarkelfPageCapture *job = [DarkelfPageCapture new];
        job.wikiHost = url.host().toNSString();
        const auto attribution = QStringLiteral("Wikipedia contributors — full-page PDF\nRevision: %1\n"
            "Article history: https://%2/w/index.php?curid=%3&action=history\n"
            "Text: CC BY-SA 4.0 — https://creativecommons.org/licenses/by-sa/4.0/\n"
            "Images may have separate licenses. See the original file pages for credits.")
            .arg(url.toString(QUrl::FullyEncoded),url.host(),QString::number(pageId));
        job.credits = attribution.toNSString();
        [job start:url.toNSURL() completion:std::move(done)];
        return [job]{ [job cancel]; };
    }
    dispatch_async(dispatch_get_main_queue(),^{ done({}, "Webpage PDF capture requires macOS 11 or newer.", false); });
    return []{};
}
void captureWebpage(const QUrl &url, CaptureResult done) {
    if (@available(macOS 11.0, *)) {
        [[DarkelfPageCapture new] start:url.toNSURL() completion:std::move(done)];
    } else done({}, "Webpage PDF capture requires macOS 11 or newer.", false);
}
#ifdef DARKELF_WEBPAGE_TEST
void captureFixture(CaptureResult done) {
    DarkelfPageCapture *job = [DarkelfPageCapture new];
    job.credits = @"Wikipedia contributors";
    [job start:nil completion:std::move(done)];
}
#endif
}
