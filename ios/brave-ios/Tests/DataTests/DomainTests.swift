// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

import BraveShared
import CoreData
import Preferences
import TestHelpers
import XCTest

@testable import BraveShields
@testable import Data

class DomainTests: CoreDataTestCase {
  let fetchRequest = NSFetchRequest<Domain>(entityName: String(describing: Domain.self))

  // Should match but with different schemes
  let url = URL(string: "http://example.com")!
  let urlHTTPS = URL(string: "https://example.com")!

  let url2 = URL(string: "http://brave.com")!
  let url2HTTPS = URL(string: "https://brave.com")!

  let compound = URL(string: "https://compound.finance")!
  let polygon = URL(string: "https://wallet.polygon.technology")!
  let walletEthAccount = "0x4D60d71F411AB671f614eD0ec5B71bEedB46287d"
  let walletEthAccount2 = "0x4d60d71f411ab671f614ed0ec5b71beedb46287d"

  let magicEden = URL(string: "https://magiceden.io")!
  let raydium = URL(string: "https://raydium.io")!
  let walletSolAccount = "8uMdzdJ6Mtsh2vGhJJGCfwo8PZrnZZ3qbT85wbo1o4xt"
  let walletSolAccount2 = "8umdzdJ6Mtsh2vFhJJGCfwo8PZrnZZ3ceT85wbo1o4dt"

  let cardanoDAppURL = URL(string: "https://supermassive.github.io/ccvault-cip-0030-test/#/")!
  let walletCardanoAccount = "1815_12_0_0"
  let walletCardanoAccount2 = "1815_12_0_1"

  private func entity(for context: NSManagedObjectContext) -> NSEntityDescription {
    return NSEntityDescription.entity(forEntityName: String(describing: Domain.self), in: context)!
  }

  func testGetOrCreate() {
    XCTAssertNotNil(Domain.getOrCreate(forUrl: url, persistent: true))
    XCTAssertEqual(try! DataController.viewContext.count(for: fetchRequest), 1)

    // Try to add the same domain again, verify no new object is created
    XCTAssertNotNil(Domain.getOrCreate(forUrl: url, persistent: true))
    XCTAssertEqual(try! DataController.viewContext.count(for: fetchRequest), 1)

    // Add another domain, verify that second object is created
    XCTAssertNotNil(Domain.getOrCreate(forUrl: url2, persistent: true))
    XCTAssertEqual(try! DataController.viewContext.count(for: fetchRequest), 2)
  }

  func testGetOrCreateURLs() {
    // This also validates that the schemes are being correctly saved
    XCTAssertEqual(url.absoluteString, Domain.getOrCreate(forUrl: url, persistent: true).url)
    XCTAssertEqual(url2.absoluteString, Domain.getOrCreate(forUrl: url2, persistent: true).url)

    let url3 = URL(string: "https://brave.com")!
    let url4 = URL(string: "data://brave.com")!
    XCTAssertEqual(url3.absoluteString, Domain.getOrCreate(forUrl: url3, persistent: true).url)
    XCTAssertEqual(url4.absoluteString, Domain.getOrCreate(forUrl: url4, persistent: true).url)
    XCTAssertEqual(try! DataController.viewContext.count(for: fetchRequest), 4)
  }

  @MainActor func testDefaultShieldSettings() {
    let domain = Domain.getOrCreate(forUrl: url, persistent: true)
    XCTAssertFalse(domain.isShieldExpected(BraveShield.allOff, considerAllShieldsOption: true))
    XCTAssertFalse(domain.isShieldExpected(BraveShield.noScript, considerAllShieldsOption: true))
    XCTAssertTrue(domain.isShieldExpected(BraveShield.fpProtection, considerAllShieldsOption: true))

    XCTAssertEqual(domain.bookmarks?.count, 0)
    XCTAssertEqual(domain.url, url.domainURL.absoluteString)
  }

  @MainActor func testAllShieldsOff() {
    let domain = Domain.getOrCreate(forUrl: url, persistent: true)

    backgroundSaveAndWaitForExpectation {
      Domain.setBraveShield(forUrl: url, shield: .allOff, isOn: true, isPrivateBrowsing: false)
    }

    XCTAssertFalse(domain.isShieldExpected(BraveShield.allOff, considerAllShieldsOption: true))
    XCTAssertFalse(domain.isShieldExpected(BraveShield.noScript, considerAllShieldsOption: true))
    XCTAssertFalse(
      domain.isShieldExpected(BraveShield.fpProtection, considerAllShieldsOption: true)
    )

    backgroundSaveAndWaitForExpectation {
      Domain.setBraveShield(forUrl: url, shield: .allOff, isOn: false, isPrivateBrowsing: false)
    }

    XCTAssertFalse(domain.isShieldExpected(BraveShield.allOff, considerAllShieldsOption: true))
    XCTAssertFalse(domain.isShieldExpected(BraveShield.noScript, considerAllShieldsOption: true))
    XCTAssertTrue(domain.isShieldExpected(BraveShield.fpProtection, considerAllShieldsOption: true))
  }

  /// Tests non-HTTPSE shields
  @MainActor func testNormalShieldSettings() {
    backgroundSaveAndWaitForExpectation {
      Domain.performChangesOnDomain(
        for: url2HTTPS,
        isPrivateBrowsing: false
      ) { domain in
        domain.domainBlockAdsAndTrackingLevel = .disabled
      }
    }

    let domain = Domain.getOrCreate(forUrl: url2HTTPS, persistent: true)
    XCTAssertEqual(domain.domainBlockAdsAndTrackingLevel, .disabled)

    backgroundSaveAndWaitForExpectation {
      Domain.performChangesOnDomain(
        for: url2HTTPS,
        isPrivateBrowsing: false
      ) { domain in
        domain.domainBlockAdsAndTrackingLevel = .standard
      }
    }

    domain.managedObjectContext?.refreshAllObjects()
    XCTAssertEqual(domain.domainBlockAdsAndTrackingLevel, .standard)
  }

  // Growser-287: no wallet dApp permission tests - the code they tested is gone.

}

extension Domain {
  fileprivate class func setBraveShield(
    forUrl url: URL,
    shield: BraveShield,
    isOn: Bool?,
    isPrivateBrowsing: Bool
  ) {
    performChangesOnDomain(for: url, isPrivateBrowsing: isPrivateBrowsing) { domain in
      let setting = (isOn == shield.globalPreference ? nil : isOn) as NSNumber?
      switch shield {
      case .allOff: domain.shield_allOff = setting
      case .fpProtection: domain.shield_fpProtection = setting
      case .noScript: domain.shield_noScript = setting
      }
    }
  }

  fileprivate class func performChangesOnDomain(
    for url: URL,
    isPrivateBrowsing: Bool,
    changes: @escaping (Domain) -> Void
  ) {
    let context = WriteContext.new(inMemory: isPrivateBrowsing)
    DataController.perform(context: context) { context in
      // Not saving here, save happens in `perform` method.
      let domain = Domain.getOrCreateInternal(
        url,
        context: context,
        saveStrategy: .delayedPersistentStore
      )
      changes(domain)
    }
  }
}
