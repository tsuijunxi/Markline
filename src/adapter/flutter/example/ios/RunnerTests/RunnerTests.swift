//
//  RunnerTests.swift
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import XCTest
import UIKit

final class RunnerTests: XCTestCase {
  private func openAdapterChecks(_ app: XCUIApplication) {
    let entry = app.buttons["适配检查"]
    XCTAssertTrue(entry.waitForExistence(timeout: 30))
    entry.tap()
  }

  private func pixels(_ screenshot: XCUIScreenshot) -> Data {
    guard let data = screenshot.image.cgImage?.dataProvider?.data else {
      XCTFail("Screenshot has no pixel data")
      return Data()
    }
    return data as Data
  }

  func testCustomViewsMountScrollAndRelayout() throws {
    continueAfterFailure = false
    let app = XCUIApplication(); app.launch(); openAdapterChecks(app)
    let attachments = app.buttons["Attachments"]
    XCTAssertTrue(attachments.waitForExistence(timeout: 20)); attachments.tap()
    let inline = app.buttons["markline-business-attachment-inline"]
    XCTAssertTrue(inline.waitForExistence(timeout: 20))
    let reference = pixels(inline.screenshot())
    inline.tap()
    func status(_ text: String) -> XCUIElement {
      return app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", text)).firstMatch
    }
    XCTAssertTrue(status("Custom view: Inline offer").waitForExistence(timeout: 5))
    let table = app.descendants(matching: .any).matching(NSPredicate(format: "identifier BEGINSWITH %@", "markline-table-block-")).firstMatch
    XCTAssertTrue(table.waitForExistence(timeout: 10))
    let hosted = app.buttons["markline-business-attachment-table"]
    for _ in 0..<8 {
      if hosted.exists && hosted.isHittable && table.frame.contains(hosted.frame) { break }
      table.swipeLeft()
    }
    XCTAssertTrue(hosted.isHittable);hosted.tap()
    XCTAssertTrue(status("Custom view: Table offer").waitForExistence(timeout: 5))
    let scrolled = XCTAttachment(screenshot: app.screenshot());scrolled.name="custom-view-table-scrolled";scrolled.lifetime = .keepAlways;add(scrolled)
    app.buttons["Reflow"].tap();XCTAssertTrue(status("Width 240").waitForExistence(timeout: 10))
    XCTAssertTrue(inline.waitForExistence(timeout: 10));inline.tap()
    XCTAssertTrue(status("Custom view: Inline offer").waitForExistence(timeout: 5))
    app.buttons["Play"].tap()
    XCTAssertTrue(inline.waitForExistence(timeout: 30))
    XCTAssertEqual(pixels(inline.screenshot()),reference)
    inline.tap();XCTAssertTrue(status("Custom view: Inline offer").waitForExistence(timeout: 5))
    let finished = XCTAttachment(screenshot: app.screenshot());finished.name="custom-view-playback-finished";finished.lifetime = .keepAlways;add(finished)
  }

  func testHostSelectionControllerSelectsAndClears() throws {
    continueAfterFailure = false
    let app = XCUIApplication(); app.launch(); openAdapterChecks(app)
    let heading = app.descendants(matching: .any)
      .matching(NSPredicate(format: "label == %@", "Direct C++ rendering")).firstMatch
    let table = app.descendants(matching: .any)
      .matching(NSPredicate(format: "label == %@", "Shared C++")).firstMatch
    XCTAssertTrue(heading.waitForExistence(timeout: 20))
    XCTAssertTrue(table.waitForExistence(timeout: 20))
    let originalHeading = pixels(heading.screenshot()), originalTable = pixels(table.screenshot())
    let select = app.buttons["markline-host-select-all"]
    XCTAssertTrue(select.waitForExistence(timeout: 10)); select.tap()
    let selected = app.descendants(matching: .any)
      .matching(NSPredicate(format: "label == %@", "Selected: Direct C++ rendering")).firstMatch
    XCTAssertTrue(selected.waitForExistence(timeout: 10))
    let copy = app.buttons["markline-selection-copy"]
    XCTAssertTrue(copy.waitForExistence(timeout: 10))
    XCTAssertNotEqual(pixels(heading.screenshot()), originalHeading)
    XCTAssertNotEqual(pixels(table.screenshot()), originalTable)
    let all = XCTAttachment(screenshot: app.screenshot()); all.name = "host-selection-all"; all.lifetime = .keepAlways; add(all)
    app.buttons["markline-host-clear-selection"].tap()
    let cleared = app.descendants(matching: .any)
      .matching(NSPredicate(format: "label == %@", "Selection cleared")).firstMatch
    XCTAssertTrue(cleared.waitForExistence(timeout: 5))
    XCTAssertFalse(copy.exists)
    XCTAssertEqual(pixels(heading.screenshot()), originalHeading)
    XCTAssertEqual(pixels(table.screenshot()), originalTable)
    let restored = XCTAttachment(screenshot: app.screenshot()); restored.name = "host-selection-cleared"; restored.lifetime = .keepAlways; add(restored)
    app.links["Flutter"].tap()
    XCTAssertTrue(app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "Opened https://flutter.dev")).firstMatch.waitForExistence(timeout: 5))
  }

  func testLongPressSelectAllAndCopy() throws {
    continueAfterFailure = false
    let app = XCUIApplication()
    app.launch(); openAdapterChecks(app)
    let heading = app.descendants(matching: .any)
      .matching(NSPredicate(format: "label == %@", "Direct C++ rendering")).firstMatch
    XCTAssertTrue(heading.waitForExistence(timeout: 20))
    heading.press(forDuration: 0.8)
    let selectAll = app.buttons["markline-selection-all"]
    let menuExists = selectAll.waitForExistence(timeout: 10)
    let menuDebug = XCTAttachment(string: app.debugDescription)
    menuDebug.name = "selection-menu-hierarchy"; menuDebug.lifetime = .keepAlways; add(menuDebug)
    let menuScreen = XCTAttachment(screenshot: app.screenshot())
    menuScreen.name = "selection-menu-screen"; menuScreen.lifetime = .keepAlways; add(menuScreen)
    XCTAssertTrue(menuExists)
    let selected = XCTAttachment(screenshot: app.screenshot())
    selected.name = "selection-word"; selected.lifetime = .keepAlways; add(selected)
    selectAll.tap()
    let copy = app.buttons["markline-selection-copy"]
    XCTAssertTrue(copy.waitForExistence(timeout: 10))
    let all = XCTAttachment(screenshot: app.screenshot())
    all.name = "selection-all"; all.lifetime = .keepAlways; add(all)
    copy.tap()
    // The UI-test runner is a background process and cannot read this app's
    // pasteboard reliably. Verify content separately with host simctl pbpaste.
    XCTAssertFalse(selectAll.exists)
  }

  func testSearchRevealsDeepTableAndReturnsToTop() throws {
    continueAfterFailure = false
    let app = XCUIApplication()
    app.launch(); openAdapterChecks(app)
    XCTAssertTrue(app.links["Flutter"].waitForExistence(timeout: 20))
    app.buttons["Long search"].tap()
    let ready = app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "2 matches, current 2")).firstMatch
    XCTAssertTrue(ready.waitForExistence(timeout: 20))
    let deep = app.links["deep needle"]
    let deepDeadline = Date().addingTimeInterval(10)
    while Date() < deepDeadline && !deep.isHittable { Thread.sleep(forTimeInterval: 0.2) }
    let deepDebug = XCTAttachment(string: app.debugDescription)
    deepDebug.name = "search-deep-hierarchy"; deepDebug.lifetime = .keepAlways; add(deepDebug)
    let deepScreen = XCTAttachment(screenshot: app.screenshot())
    deepScreen.name = "search-deep-screen"; deepScreen.lifetime = .keepAlways; add(deepScreen)
    XCTAssertTrue(deep.isHittable, "Selected table match remained outside the viewport")
    let attachment = XCTAttachment(screenshot: app.screenshot())
    attachment.name = "search-navigation-deep"; attachment.lifetime = .keepAlways; add(attachment)
    deep.tap()
    XCTAssertTrue(app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "Opened https://example.test/deep")).firstMatch.waitForExistence(timeout: 5))
    app.buttons["Query"].tap()
    Thread.sleep(forTimeInterval: 0.4)
    let returned = XCTAttachment(screenshot: app.screenshot())
    returned.name = "search-navigation-return"; returned.lifetime = .keepAlways; add(returned)
    let hierarchy = XCTAttachment(string: app.debugDescription)
    hierarchy.name = "search-navigation-return-hierarchy"; hierarchy.lifetime = .keepAlways; add(hierarchy)
    let first = app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "2 matches, current 1")).firstMatch
    XCTAssertTrue(first.waitForExistence(timeout: 5), "Query action did not select the previous match")
    let top = app.links["top needle"]
    XCTAssertTrue(top.waitForExistence(timeout: 5))
    let viewport = app.scrollViews.firstMatch
    XCTAssertTrue(viewport.frame.contains(top.frame), "Previous match did not return inside the viewport")
    // Flutter can expose a visible virtual link with isHittable=false after an
    // implicit scroll. Verify physical touch and the host result separately.
    top.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: 0.5)).tap()
    XCTAssertTrue(app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "Opened https://example.test/top")).firstMatch.waitForExistence(timeout: 5))
  }

  func testDocumentQueriesReturnNativeResults() throws {
    continueAfterFailure = false
    let app = XCUIApplication()
    app.launch(); openAdapterChecks(app)
    let document = app.descendants(matching: .any)["markline-document"].firstMatch
    XCTAssertTrue(document.waitForExistence(timeout: 20))
    let link = app.links["Flutter"]
    XCTAssertTrue(link.waitForExistence(timeout: 20))
    let before = pixels(link.screenshot())
    app.buttons["Query"].tap()
    let result = app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "1 heading, 2 matches")).firstMatch
    XCTAssertTrue(result.waitForExistence(timeout: 10))
    let deadline = Date().addingTimeInterval(10)
    while Date() < deadline && pixels(link.screenshot()) == before {
      Thread.sleep(forTimeInterval: 0.2)
    }
    XCTAssertNotEqual(pixels(link.screenshot()), before, "Search highlight did not paint the link")
    let attachment = XCTAttachment(screenshot: document.screenshot())
    attachment.name = "search-highlights"; attachment.lifetime = .keepAlways; add(attachment)
    link.tap()
    XCTAssertTrue(app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "Opened https://flutter.dev")).firstMatch.waitForExistence(timeout: 5))
  }

  func testLinkInvokesHostCallback() throws {
    continueAfterFailure = false
    let app = XCUIApplication()
    app.launch(); openAdapterChecks(app)
    let link = app.links["Flutter"]
    XCTAssertTrue(link.waitForExistence(timeout: 20))
    link.tap()
    XCTAssertTrue(app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "Opened https://flutter.dev")).firstMatch.waitForExistence(timeout: 5))
  }

  func testStreamingMatchesWholeDocumentAndCodeScrolls() throws {
    continueAfterFailure = false
    let app = XCUIApplication()
    app.launch(); openAdapterChecks(app)
    let streaming = app.buttons["Streaming"]
    XCTAssertTrue(streaming.waitForExistence(timeout: 20))
    let code = app.descendants(matching: .any)
      .matching(NSPredicate(format: "identifier BEGINSWITH %@", "markline-code-block-"))
      .firstMatch
    XCTAssertTrue(code.waitForExistence(timeout: 20))

    let document = app.descendants(matching: .any)["markline-document"].firstMatch
    XCTAssertTrue(document.waitForExistence(timeout: 20))
    let photo = app.images["Inline photo"]
    XCTAssertTrue(photo.waitForExistence(timeout: 20))
    let imageDeadline = Date().addingTimeInterval(20)
    while Date() < imageDeadline && abs(photo.frame.width / max(1, photo.frame.height) - 3) > 0.05 {
      Thread.sleep(forTimeInterval: 0.2)
    }
    XCTAssertEqual(photo.frame.width / max(1, photo.frame.height), 3, accuracy: 0.05,
                   "The decoded image dimensions did not reach native layout")
    XCTAssertTrue(app.images["Table photo"].exists)
    let whole = document.screenshot()
    let wholeAttachment = XCTAttachment(screenshot: whole)
    wholeAttachment.name = "whole-document"
    wholeAttachment.lifetime = .keepAlways
    add(wholeAttachment)

    streaming.tap()
    var sawIntermediate = false
    var matchingFrames = 0
    let deadline = Date().addingTimeInterval(25)
    while Date() < deadline && matchingFrames < 2 {
      Thread.sleep(forTimeInterval: 0.4)
      guard document.exists && document.frame.height > 0 else {
        sawIntermediate = true
        continue
      }
      if pixels(document.screenshot()) == pixels(whole) {
        if sawIntermediate { matchingFrames += 1 }
      } else {
        sawIntermediate = true
        matchingFrames = 0
      }
    }
    XCTAssertTrue(sawIntermediate, "The stream never changed the rendered frame")
    XCTAssertEqual(matchingFrames, 2, "Streaming did not converge to the whole-document image")

    let finalAttachment = XCTAttachment(screenshot: document.screenshot())
    finalAttachment.name = "stream-finished"
    finalAttachment.lifetime = .keepAlways
    add(finalAttachment)

    let beforeScroll = pixels(document.screenshot())
    let from = code.coordinate(withNormalizedOffset: CGVector(dx: 0.85, dy: 0.5))
    let to = code.coordinate(withNormalizedOffset: CGVector(dx: 0.2, dy: 0.5))
    from.press(forDuration: 0.05, thenDragTo: to)
    Thread.sleep(forTimeInterval: 0.5)
    XCTAssertNotEqual(pixels(document.screenshot()), beforeScroll,
                      "Code did not move after a horizontal drag")
  }

  func testBusinessCardChromeAndCrossCardSelection() throws {
    continueAfterFailure = false
    let app = XCUIApplication()
    app.launch(); openAdapterChecks(app)
    XCTAssertTrue(app.links["Flutter"].waitForExistence(timeout: 20))
    app.buttons["Cards"].tap()
    let title = app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "Card description")).firstMatch
    XCTAssertTrue(title.waitForExistence(timeout: 20))
    app.buttons["Details"].tap()
    XCTAssertTrue(app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "Card details")).firstMatch.waitForExistence(timeout: 5))
    app.buttons["Save"].tap()
    XCTAssertTrue(app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "Card saved")).firstMatch.waitForExistence(timeout: 5))
    let link = app.links["card link"]
    XCTAssertTrue(link.waitForExistence(timeout: 5))
    link.tap()
    XCTAssertTrue(app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "Opened https://example.test/card")).firstMatch.waitForExistence(timeout: 5))

    let gallery = app.descendants(matching: .any)["markline-business-gallery"].firstMatch
    XCTAssertTrue(gallery.waitForExistence(timeout: 5))
    let galleryBefore = pixels(gallery.screenshot())
    gallery.coordinate(withNormalizedOffset: CGVector(dx: 0.9, dy: 0.5))
      .press(forDuration: 0.05, thenDragTo: gallery.coordinate(withNormalizedOffset: CGVector(dx: 0.1, dy: 0.5)))
    let deadline = Date().addingTimeInterval(5)
    while Date() < deadline && pixels(gallery.screenshot()) == galleryBefore {
      Thread.sleep(forTimeInterval: 0.2)
    }
    XCTAssertNotEqual(pixels(gallery.screenshot()), galleryBefore, "Business gallery did not move")
    let mounted = XCTAttachment(screenshot: app.screenshot())
    mounted.name = "business-card-after-gallery-scroll"; mounted.lifetime = .keepAlways; add(mounted)

    let before = app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "Before card.")).firstMatch
    let after = app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "After card.")).firstMatch
    XCTAssertTrue(before.exists && after.exists)
    title.press(forDuration: 0.8)
    let selectAll = app.buttons["markline-selection-all"]
    XCTAssertTrue(selectAll.waitForExistence(timeout: 10))
    let beforePixels = pixels(before.screenshot())
    let afterPixels = pixels(after.screenshot())
    selectAll.tap()
    let copy = app.buttons["markline-selection-copy"]
    XCTAssertTrue(copy.waitForExistence(timeout: 10))
    XCTAssertNotEqual(pixels(before.screenshot()), beforePixels, "Selection did not reach paragraph before the card")
    XCTAssertNotEqual(pixels(after.screenshot()), afterPixels, "Selection did not reach paragraph after the card")
    let selected = XCTAttachment(screenshot: app.screenshot())
    selected.name = "business-card-cross-selection"; selected.lifetime = .keepAlways; add(selected)
    copy.tap()
    XCTAssertFalse(selectAll.exists)
    // Clipboard contents are checked from the host with simctl pbpaste.
  }


  func testHostSelectionActionClearsAndDispatchesSelectedText() throws {
    continueAfterFailure = false
    let app = XCUIApplication()
    app.launch(); openAdapterChecks(app)
    XCTAssertTrue(app.links["Flutter"].waitForExistence(timeout: 20))
    app.buttons["Cards"].tap()
    let title = app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "Card description")).firstMatch
    XCTAssertTrue(title.waitForExistence(timeout: 20))
    title.press(forDuration: 0.8)
    let selectAll = app.buttons["markline-selection-all"]
    XCTAssertTrue(selectAll.waitForExistence(timeout: 10))
    selectAll.tap()
    let review = app.buttons["markline-selection-action-review"]
    XCTAssertTrue(review.waitForExistence(timeout: 10))
    review.tap()
    let result = app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "Reviewed selection: Before card.")).firstMatch
    XCTAssertTrue(result.waitForExistence(timeout: 10))
    XCTAssertFalse(selectAll.exists)
    XCTAssertFalse(review.exists)
  }

  func testRelayoutChangesWidthAndReturnsToOriginalPixels() throws {
    continueAfterFailure = false
    let app = XCUIApplication()
    app.launch(); openAdapterChecks(app)
    let document = app.descendants(matching: .any)["markline-document"].firstMatch
    XCTAssertTrue(document.waitForExistence(timeout: 20))
    let photo = app.images["Inline photo"]
    XCTAssertTrue(photo.waitForExistence(timeout: 20))
    let imageDeadline = Date().addingTimeInterval(15)
    while Date() < imageDeadline && abs(photo.frame.width / max(1, photo.frame.height) - 3) > 0.05 {
      Thread.sleep(forTimeInterval: 0.2)
    }
    XCTAssertEqual(photo.frame.width / max(1, photo.frame.height), 3, accuracy: 0.05)
    let width = document.frame.width
    let baseline = pixels(document.screenshot())
    app.buttons["Reflow"].tap()
    let narrow = app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "Width 240")).firstMatch
    XCTAssertTrue(narrow.waitForExistence(timeout: 15))
    let narrowDeadline = Date().addingTimeInterval(10)
    while Date() < narrowDeadline && abs(document.frame.width - width * 0.75) > 2 {
      Thread.sleep(forTimeInterval: 0.2)
    }
    XCTAssertEqual(document.frame.width, width * 0.75, accuracy: 2)
    let attachment = XCTAttachment(screenshot: document.screenshot())
    attachment.name = "relayout-narrow"; attachment.lifetime = .keepAlways; add(attachment)
    app.links["Flutter"].tap()
    XCTAssertTrue(app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "Opened https://flutter.dev")).firstMatch.waitForExistence(timeout: 5))
    app.buttons["Reflow"].tap()
    XCTAssertTrue(app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "Width 320")).firstMatch.waitForExistence(timeout: 15))
    let restoredDeadline = Date().addingTimeInterval(10)
    while Date() < restoredDeadline && pixels(document.screenshot()) != baseline {
      Thread.sleep(forTimeInterval: 0.2)
    }
    XCTAssertEqual(document.frame.width, width, accuracy: 2)
    XCTAssertEqual(pixels(document.screenshot()), baseline, "Round-trip reflow changed final document pixels")
  }

}
