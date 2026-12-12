/* Copyright (c) 2023 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#import "brave/browser/mac/sparkle_glue.h"

#include <sys/mount.h>
#include <sys/stat.h>

#include <string>

#include "base/apple/bundle_locations.h"
#include "base/apple/foundation_util.h"
#import "base/apple/scoped_nsautorelease_pool.h"
#include "base/check.h"
#include "base/command_line.h"
#include "base/logging.h"
#include "base/strings/sys_string_conversions.h"
#include "base/system/sys_info.h"
#include "base/task/sequenced_task_runner.h"  // Growser-gh115
#include "base/task/thread_pool.h"
#import "brave/browser/mac/su_updater.h"
#include "brave/browser/update_util.h"
#include "brave/browser/updater/buildflags.h"
#include "brave/common/brave_channel_info.h"
#include "brave/components/brave_origin/buildflags/buildflags.h"
#include "brave/components/constants/brave_switches.h"
#include "brave/components/growser_backend/backend_route.h"  // Growser-347
#include "chrome/browser/browser_process.h"  // Growser-gh115
#include "chrome/browser/upgrade_detector/build_state.h"  // Growser-gh115
#include "chrome/common/channel_info.h"
#include "chrome/common/chrome_constants.h"

#if BUILDFLAG(ENABLE_OMAHA4)
#include "brave/browser/updater/features.h"
#endif

#if !defined(__has_feature) || !__has_feature(objc_arc)
#error "This file requires ARC support."
#endif

namespace {

std::string GetUpdateChannel() {
  std::string channel_name = brave::GetChannelName();
  if (channel_name == "release")
    channel_name = "stable";
  return base::SysInfo::OperatingSystemArchitecture() == "x86_64"
             ? channel_name
             : channel_name + "-arm64";
}

NSString* GetVersionFromAppcastItem(id item) {
  return [item performSelector:@selector(displayVersionString)];
}

std::string GetDescriptionFromAppcastItem(id item) {
  NSString* description =
      [NSString stringWithFormat:@"AppcastItem(Date: %@, Version: %@)",
          [item performSelector:@selector(dateString)],
          GetVersionFromAppcastItem(item)];
  return base::SysNSStringToUTF8(description);
}

bool g_tried_creating_shared_sparkle_glue = false;
SparkleGlue* __strong g_shared_sparkle_glue = nil;

}  // namespace

@implementation SparkleGlue
{
  SUUpdater* __strong _su_updater;

  BOOL _registered;
  BOOL _updateWillBeInstalledOnQuit;
  // Growser-gh115: the "Update the browser" setting, and whether the check in
  // flight is one the user asked for.
  BOOL _automaticUpdatesEnabled;
  BOOL _userCheck;

  NSString* __strong _appPath;
  NSString* __strong _new_version;

  // The most recent kAutoupdateStatusNotification notification posted.
  NSNotification* __strong _recentNotification;
}

#pragma mark - SparkleGlue

+ (instancetype)sharedSparkleGlue {
  if (brave::UpdateEnabled() && !g_tried_creating_shared_sparkle_glue) {
    g_tried_creating_shared_sparkle_glue = true;

    g_shared_sparkle_glue = [[SparkleGlue alloc] init];
    [g_shared_sparkle_glue loadParameters];
    if (![g_shared_sparkle_glue loadSparkleFramework]) {
      VLOG(0) << "brave update: Failed to load sparkle framework";
      g_shared_sparkle_glue = nil;
    }
  }
  return g_shared_sparkle_glue;
}

+ (void)setSharedSparkleGlueForTesting:(SparkleGlue*)glue {
  g_tried_creating_shared_sparkle_glue = true;
  g_shared_sparkle_glue = glue;
}

- (void)setUpdaterForTesting:(id)updater {
  _su_updater = updater;
  _registered = true;  // Growser-gh115: lets tests run checks.
}

- (instancetype)init {
  if (self = [super init]) {
    _registered = false;
    _su_updater = nil;
    _automaticUpdatesEnabled = YES;  // Growser-gh115
    return self;
  } else {
    return nil;
  }
}

- (BOOL)loadSparkleFramework {
#if BUILDFLAG(ENABLE_OMAHA4)
  // Loading Sparkle (in particular its sharedUpdater) already activates some
  // of its functionality. We do not want this to happen when we use Omaha 4.
  DUMP_WILL_BE_CHECK(!brave_updater::ShouldUseOmaha4());
#endif

  if (!_appPath) {
    return NO;
  }

  if ([self isOnReadOnlyFilesystem])
    return NO;

  DCHECK(!_su_updater);

  NSString* sparkle_path =
      [[base::apple::FrameworkBundle() privateFrameworksPath]
          stringByAppendingPathComponent:@"Sparkle.framework"];
  DCHECK(sparkle_path);

  NSBundle* sparkle_bundle = [NSBundle bundleWithPath:sparkle_path];
  [sparkle_bundle load];

  _registered = false;

  Class sparkle_class = [sparkle_bundle classNamed:@"SUUpdater"];
  _su_updater = [sparkle_class sharedUpdater];

  return YES;
}

- (void)registerWithSparkle {
  // This can be called by BraveBrowserMainPartsMac::PreMainMessageLoopStart()
  // again when browser is relaunched.
  if (_registered) {
    return;
  }

  DCHECK(brave::UpdateEnabled());
  DCHECK(_su_updater);

  [self updateStatus:kAutoupdateRegistering version:nil error:nil];

  _registered = true;

  [_su_updater setDelegate:self];

  // Background update check interval.
  constexpr NSTimeInterval kBraveUpdateCheckIntervalInSec = 3 * 60 * 60;
  [_su_updater setUpdateCheckInterval:kBraveUpdateCheckIntervalInSec];

  [_su_updater setAutomaticallyDownloadsUpdates:YES];

  // We only want to perform automatic update checks if we have write
  // access to the installation directory. Such access can be checked
  // with SUSystemUpdateInfo:systemAllowsAutomaticUpdatesForHost.
  // The following makes _su_updater call this method for us because
  // we setAutomaticallyDownloadUpdates:YES above.
  if ([_su_updater automaticallyDownloadsUpdates]) {
    // Growser-gh115: and only while the user lets the browser update.
    [_su_updater setAutomaticallyChecksForUpdates:_automaticUpdatesEnabled];
  }

  // growser (#168): check once shortly after launch. Sparkle's scheduled
  // check only fires on the interval above and a relaunch does not bring it
  // forward, so a browser that is left running for days - or one whose About
  // page is broken, which is the only manual trigger the product has - can
  // sit on a stale build indefinitely. The owner sat a month on one that way.
  // A restart is the thing every user tries; this makes it work.
  //
  // Delayed rather than immediate: startup is the busiest moment of the
  // process and an update check is never urgent to the second. WithoutUi so
  // a routine check cannot put a dialog in front of someone who just opened
  // their browser; the download is automatic and installs on quit as before.
  constexpr NSTimeInterval kGrowserStartupCheckDelayInSec = 10;
  __weak SparkleGlue* weakSelf = self;
  dispatch_after(
      dispatch_time(DISPATCH_TIME_NOW,
                    (int64_t)(kGrowserStartupCheckDelayInSec * NSEC_PER_SEC)),
      dispatch_get_main_queue(), ^{
        SparkleGlue* strongSelf = weakSelf;
        if (strongSelf) {
          [strongSelf runStartupCheck];  // Growser-gh115
        }
      });

  [self updateStatus:kAutoupdateRegistered version:nil error:nil];
}

- (NSString*)appInfoPlistPath {
  // NSBundle ought to have a way to access this path directly, but it
  // doesn't.
  return [[_appPath stringByAppendingPathComponent:@"Contents"]
      stringByAppendingPathComponent:@"Info.plist"];
}

// Returns the version of the currently-installed application on disk.
// If not, returns running version.
- (NSString*)currentlyInstalledVersion {
  // We don't know currently installed version from property list because
  // sparkle updates it when relaunching.
  // So, caching version when new candidate is found and use it.
  if (_updateWillBeInstalledOnQuit) {
    return _new_version;
  }

  NSString* appInfoPlistPath = [self appInfoPlistPath];
  NSDictionary* infoPlist =
      [NSDictionary dictionaryWithContentsOfFile:appInfoPlistPath];
  return base::apple::ObjCCast<NSString>(
      [infoPlist objectForKey:@"CFBundleShortVersionString"]);
}

- (void)checkForUpdates {
  DCHECK(_registered);

  if ([self asyncOperationPending]) {
    // Update check already in process; return without doing anything.
    return;
  }
  // Growser-gh115: Sparkle ignores a check while an update waits for quit
  // (SUUpdater checkForUpdatesWithDriver:) and never calls back, so the
  // status would stay at "checking" until quit.
  if (_updateWillBeInstalledOnQuit) {
    _userCheck = NO;
    [self determineUpdateStatusAsync];
    return;
  }

  [self updateStatus:kAutoupdateChecking version:nil error:nil];

  [_su_updater checkForUpdatesInBackgroundWithoutUi];
}

- (BOOL)relaunch {
  if (_updateWillBeInstalledOnQuit && _su_updater.driver) {
    [_su_updater.driver installWithToolAndRelaunch:YES
                           displayingUserInterface:NO];
    return true;
  }
  return false;
}

- (void)checkForUpdatesInBackground {
  DCHECK(_registered);
  [_su_updater checkForUpdatesInBackgroundWithoutUi];
}

// Growser-gh115
- (void)runStartupCheck {
  if (_automaticUpdatesEnabled) {
    [self checkForUpdatesInBackground];
  }
}

- (BOOL)automaticUpdatesEnabled {
  return _automaticUpdatesEnabled;
}

- (void)setAutomaticUpdatesEnabled:(BOOL)enabled {
  if (_automaticUpdatesEnabled == enabled) {
    return;
  }
  _automaticUpdatesEnabled = enabled;
  [_su_updater setAutomaticallyChecksForUpdates:enabled];
  if (!enabled) {
    [self abortPendingInstall];
    return;
  }
  _userCheck = NO;
  if (_registered) {
    [self checkForUpdatesInBackground];
  }
}

- (void)checkForUpdatesNow {
  _userCheck = YES;
  [self checkForUpdates];
}

// An update downloaded while the user let the browser update installs on
// quit; turning updates off must keep the running version, so drop it.
- (void)abortPendingInstall {
  if (!_updateWillBeInstalledOnQuit) {
    return;
  }
  VLOG(0) << "brave update: updates are off, dropping the pending install";
  [_su_updater.driver abortUpdate];
  _updateWillBeInstalledOnQuit = NO;
  _new_version = nil;
  // The upgrade detector saw the pending version; without this its
  // "relaunch to update" stays until the next poll, up to two hours.
  if (g_browser_process) {
    g_browser_process->GetBuildState()->SetUpdate(
        BuildState::UpdateType::kNone, base::Version(), std::nullopt);
  }
  [self determineUpdateStatusAsync];
}

- (void)updateStatus:(AutoupdateStatus)status
             version:(NSString*)version
               error:(NSString*)error {
  NSMutableDictionary* dictionary =
      [NSMutableDictionary dictionaryWithObject:@(status)
                                         forKey:kAutoupdateStatusStatus];
  if (version.length) {
    dictionary[kAutoupdateStatusVersion] = version;
  }
  if (error.length) {
    dictionary[kAutoupdateStatusErrorMessages] = error;
  }

  NSNotification* notification =
      [NSNotification notificationWithName:kAutoupdateStatusNotification
                                    object:self
                                  userInfo:dictionary];
  _recentNotification = notification;

  [NSNotificationCenter.defaultCenter postNotification:notification];
}

- (BOOL)isOnReadOnlyFilesystem {
  const char* appPathC = _appPath.fileSystemRepresentation;
  struct statfs statfsBuf;

  if (statfs(appPathC, &statfsBuf) != 0) {
    PLOG(ERROR) << "statfs";
    // Be optimistic about the filesystem's writability.
    return NO;
  }

  return (statfsBuf.f_flags & MNT_RDONLY) != 0;
}

- (void)loadParameters {
  NSBundle* appBundle = base::apple::OuterBundle();
  NSString* appPath = appBundle.bundlePath;
  if (!appPath) {
    // If parameters required for sparkle are missing, don't use it.
    return;
  }

  _appPath = [appPath copy];
}

- (AutoupdateStatus)recentStatus {
  NSDictionary* dictionary = _recentNotification.userInfo;
  NSNumber* status = base::apple::ObjCCastStrict<NSNumber>(
      [dictionary objectForKey:kAutoupdateStatusStatus]);
  return static_cast<AutoupdateStatus>(status.intValue);
}

- (NSNotification*)recentNotification {
  return _recentNotification;
}

- (BOOL)asyncOperationPending {
  AutoupdateStatus status = [self recentStatus];
  return status == kAutoupdateRegistering ||
         status == kAutoupdateChecking ||
         status == kAutoupdateInstalling;
}

- (void)determineUpdateStatusAsync {
  DCHECK(NSThread.isMainThread);

  base::ThreadPool::PostTask(FROM_HERE,
                             {base::MayBlock(), base::TaskPriority::BEST_EFFORT,
                              base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN},
                             base::BindOnce(^{
                               [self determineUpdateStatus];
                             }));
}

// Runs on a thread managed by WorkerPool.
- (void)determineUpdateStatus {
  DCHECK(!NSThread.isMainThread);

  NSString* version = [self currentlyInstalledVersion];

  [self performSelectorOnMainThread:@selector(determineUpdateStatusForVersion:)
                         withObject:version
                      waitUntilDone:NO];
}

- (void)determineUpdateStatusForVersion:(NSString*)version {
  DCHECK(NSThread.isMainThread);

  AutoupdateStatus status;
  if (_updateWillBeInstalledOnQuit) {
    // If this object was notified that an update will be installed, then don't
    // even bother to compare versions.
    status = kAutoupdateInstalled;
  } else {
    NSString* currentVersion = base::SysUTF8ToNSString(chrome::kChromeVersion);
    if (!version) {
      // If the version on disk could not be determined, assume that
      // whatever's running is current.
      version = currentVersion;
      status = kAutoupdateCurrent;
    } else if ([version isEqualToString:currentVersion]) {
      status = kAutoupdateCurrent;
    } else {
      // If the version on disk doesn't match what's currently running, an
      // update must have been applied in the background, without this app's
      // direct participation.  Leave _updateWillBeInstalledOnQuit alone
      // because there's no direct knowledge of what actually happened.
      status = kAutoupdateInstalled;
    }
  }

  [self updateStatus:status version:version error:nil];
}

#pragma mark - SUUpdaterDelegate

- (void)updater:(id)updater didFinishLoadingAppcast:(id)appcast {
  VLOG(0) << "brave update: did finish loading appcast";

  [self updateStatus:kAutoupdateChecking version:nil error:nil];
}

- (void)updater:(id)updater didFindValidUpdate:(id)item {
  VLOG(0) << "brave update: did find valid update with " +
             GetDescriptionFromAppcastItem(item);

  // Caching update candidate version.
  // See the comments of |currentlyInstalledVersion|.
  _new_version = GetVersionFromAppcastItem(item);

  [self updateStatus:kAutoupdateAvailable
             version:GetVersionFromAppcastItem(item)
               error:nil];
}

- (void)updaterDidNotFindUpdate:(id)updater {
  VLOG(0) << "brave update: did not find update";

  _userCheck = NO;  // Growser-gh115
  [self determineUpdateStatusAsync];
}

- (void)updater:(id)updater
    willDownloadUpdate:(id)item
           withRequest:(NSMutableURLRequest *)request {
  VLOG(0) << "brave update: willDownloadUpdate with " +
             GetDescriptionFromAppcastItem(item);
  [self updateStatus:kAutoupdateInstalling
             version:nil
               error:nil];
}

- (void)updater:(id)updater
    failedToDownloadUpdate:(id)item
                     error:(NSError *)error {
  VLOG(0) << "brave update: failed to download update with " +
                 GetDescriptionFromAppcastItem(item) + " with error - " +
                 base::SysNSStringToUTF8([error description]);
  [self updateStatus:kAutoupdateInstallFailed
             version:nil
               error:[error localizedDescription]];
}

- (void)userDidCancelDownload:(id)updater {
  VLOG(0) << "brave update: user did cancel download";
  [self updateStatus:kAutoupdateInstallFailed
               version:nil
                 error:nil];
}

- (void)updater:(id)updater willInstallUpdate:(id)item {
  VLOG(0) << "brave update: will install update with " +
             GetDescriptionFromAppcastItem(item);
  [self updateStatus:kAutoupdateInstalling
             version:nil
               error:nil];
}

- (void)updater:(id)updater
    willInstallUpdateOnQuit:(id)item
    immediateInstallationInvocation:(NSInvocation *)invocation {
  VLOG(0) << "brave update: will install update on quit with " +
             GetDescriptionFromAppcastItem(item);

  _updateWillBeInstalledOnQuit = YES;
  // Growser-gh115: a check that was already running when the user turned
  // updates off must not install; the user's own "Check now" may.
  // The abort waits until this callback returns: Sparkle arms its one-week
  // "ready to install" alert after it, and only a later abort finds that
  // timer and cancels it.
  if (!_automaticUpdatesEnabled && !_userCheck) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(^{
          if (!self->_automaticUpdatesEnabled) {
            [self abortPendingInstall];
          } else {
            [self determineUpdateStatusAsync];
          }
        }));
    return;
  }

  [self determineUpdateStatusAsync];
}

- (void)updater:(id)updater didAbortWithError:(NSError *)error {
  VLOG(0) << "brave update: did abort with error: " +
             base::SysNSStringToUTF8([error localizedDescription]);
  _userCheck = NO;  // Growser-gh115
  /* Error code. See SUErrors.h
    // Appcast phase errors.
    SUAppcastParseError = 1000,
    SUNoUpdateError = 1001,
    SUAppcastError = 1002,
    SURunningFromDiskImageError = 1003,

    // Download phase errors.
    SUTemporaryDirectoryError = 2000,
    SUDownloadError = 2001,

    // Extraction phase errors.
    SUUnarchivingError = 3000,
    SUSignatureError = 3001,

    // Installation phase errors.
    SUFileCopyFailure = 4000,
    SUAuthenticationFailure = 4001,
    SUMissingUpdateError = 4002,
    SUMissingInstallerToolError = 4003,
    SURelaunchError = 4004,
    SUInstallationError = 4005,
    SUDowngradeError = 4006,
    SUInstallationCancelledError = 4007,

    // System phase errors
    SUSystemPowerOffError = 5000
  */
  const int error_code = [error code];
  // SUNoUpdateError. Just return.
  // Status is updated by updaterDidNotFindUpdate().
  if (error_code == 1001)
    return;

  AutoupdateStatus status;
  // Treats 1XXX errors as checking error and all others are as install failed.
  if (error_code < 2000)
    status = kAutoupdateCheckFailed;
  else
    status = kAutoupdateInstallFailed;

  [self updateStatus:status
             version:nil
               error:[error localizedDescription]];
}

- (NSString*)feedURLStringForUpdater:(id)__unused updater {
  auto* command = base::CommandLine::ForCurrentProcess();
  if (command->HasSwitch(switches::kUpdateFeedURL)) {
    return base::SysUTF8ToNSString(
        command->GetSwitchValueASCII(switches::kUpdateFeedURL));
  }

  // growser (#35): auto-update appcast feed is hosted on our site
  // (https://growser.org/sparkle/<channel>/appcast.xml, GitHub Pages on
  // growser.org). Bundles are served from growser.org/mac/ (Cloudflare R2
  // through the backend worker, growser#264); dl.growser.org never existed.
  // The --update-feed-url switch still overrides this for testing.
  std::string channel = GetUpdateChannel();
  if (channel.empty())
    channel = "stable";
  // Growser-347: Sparkle has its own connection, outside the request hook,
  // so it asks the route itself. The mirror serves the same appcast with its
  // archive on the mirror; the archive's EdDSA signature is checked either way.
  NSString* url = [NSString
      stringWithFormat:@"https://%s/sparkle/%s/appcast.xml",
                       growser_backend::IsOnMirror() ? growser_backend::kMirrorHost
                                                     : "growser.org",
                       channel.c_str()];
  // Growser-191: say it out loud. The channel comes from the build's own
  // officialness (brave::GetChannelName returns "developer" for a
  // non-official build and the bundle's channel - "stable" here - otherwise),
  // so the feed moved the day macOS started building official and nobody
  // could see it: every check failed with "an error occurred in retrieving
  // update information" and the address it had tried appeared nowhere. It
  // took three rounds of publishing candidate paths to find out which one the
  // browser wanted. One line, and the next person reads it instead.
  LOG(INFO) << "brave update: feed url is " << base::SysNSStringToUTF8(url);
  return url;
}
@end

namespace sparkle_glue {

bool SparkleEnabled() {
  return [SparkleGlue sharedSparkleGlue] != nil;
}

std::u16string CurrentlyInstalledVersion() {
  SparkleGlue* sparkleGlue = [SparkleGlue sharedSparkleGlue];
  NSString* version = [sparkleGlue currentlyInstalledVersion];
  return base::SysNSStringToUTF16(version);
}

}  // namespace sparkle_glue
