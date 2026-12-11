// D120: the macOS side of the printed score. Pages go into the PDF as vectors through JUCE's own CoreGraphics
// context, which JUCE does not export: these two internal headers are what it takes to use it.
#import <Cocoa/Cocoa.h>
#import <CoreText/CoreText.h>
#import <PDFKit/PDFKit.h>
#include "ScoreEngraver.h"
#include <juce_core/native/juce_CFHelpers_mac.h>
#include <juce_graphics/native/juce_CoreGraphicsContext_mac.h>

namespace composer::print
{
namespace
{
CGFloat points(int pageUnits) { return pageUnits * 72.0 / 254.0; }

NSURL* urlOf(const juce::File& file)
{
    return [NSURL fileURLWithPath:[NSString stringWithUTF8String:file.getFullPathName().toRawUTF8()]];
}
}

// Music glyphs inside running text (the tempo's note) name the font by family.
void registerEngravingFont(const juce::File& file)
{
    CTFontManagerRegisterFontsForURL((CFURLRef) urlOf(file), kCTFontManagerScopeProcess, nullptr);
}

juce::Result writePdf(const ScorePages& pages, const juce::File& file)
{
    const auto failed = juce::Result::fail("The PDF could not be written: " + file.getFileName());
    juce::TemporaryFile temporary(file);
    CGRect box = CGRectMake(0, 0, points(pages.pageWidth()), points(pages.pageHeight()));
    CGContextRef pdf = CGPDFContextCreateWithURL((CFURLRef) urlOf(temporary.getFile()), &box, nullptr);
    if (pdf == nullptr) return failed;
    for (int page = 0; page < pages.count(); ++page)
    {
        CGPDFContextBeginPage(pdf, nullptr);
        {
            juce::CoreGraphicsContext context(pdf, static_cast<float>(box.size.height));
            juce::Graphics g(context);
            pages.draw(g, page, { 0.0f, 0.0f, static_cast<float>(box.size.width), static_cast<float>(box.size.height) });
        }
        CGPDFContextEndPage(pdf);
    }
    CGPDFContextClose(pdf);
    CGContextRelease(pdf);
    return temporary.getFile().getSize() > 0 && temporary.overwriteTargetFileWithTemporary() ? juce::Result::ok() : failed;
}

juce::Result printPdf(const juce::File& file, int pageWidth, int pageHeight)
{
    @autoreleasepool
    {
        PDFDocument* document = [[[PDFDocument alloc] initWithURL:urlOf(file)] autorelease];
        if (document == nil) return juce::Result::fail("The pages could not be prepared for printing.");
        NSPrintInfo* info = [[[NSPrintInfo sharedPrintInfo] copy] autorelease];
        info.paperSize = NSMakeSize(points(pageWidth), points(pageHeight));
        info.orientation = pageWidth > pageHeight ? NSPaperOrientationLandscape : NSPaperOrientationPortrait;
        // The print panel; a cancel is not a failure.
        [[document printOperationForPrintInfo:info scalingMode:kPDFPrintPageScaleDownToFit autoRotate:YES] runOperation];
        return juce::Result::ok();
    }
}
}
