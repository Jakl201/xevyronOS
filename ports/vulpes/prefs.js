/* What is different in a browser that does not come from Mozilla: it sends Mozilla no reports about itself, takes part in no
 * studies and shows no advertisements that Mozilla has sold, and there are no updates to look for. This system has no setting for a standard browser. */
pref("startup.homepage_override_url", "");
pref("startup.homepage_welcome_url", "");
pref("startup.homepage_welcome_url.additional", "");
pref("browser.aboutwelcome.enabled", false);
pref("app.update.enabled", false);
pref("app.update.interval", 86400);
pref("app.update.promptWaitTime", 86400);
pref("app.update.url.manual", "https://github.com/Jakl201/xevyronOS");
pref("app.update.url.details", "https://github.com/Jakl201/xevyronOS");
pref("app.update.checkInstallTime.days", 63);
pref("app.update.badgeWaitTime", 0);
pref("termsofuse.bypassNotification", true);
pref("datareporting.policy.dataSubmissionEnabled", false);
pref("datareporting.healthreport.uploadEnabled", false);
pref("datareporting.usage.uploadEnabled", false);
pref("toolkit.telemetry.server", "");
pref("app.normandy.enabled", false);
pref("app.normandy.api_url", "");
pref("app.shield.optoutstudies.enabled", false);
pref("browser.shell.checkDefaultBrowser", false);
pref("browser.newtabpage.activity-stream.showSponsored", false);
pref("browser.newtabpage.activity-stream.showSponsoredTopSites", false);
pref("browser.urlbar.suggest.quicksuggest.sponsored", false);
pref("nimbus.rollouts.enabled", false);
pref("extensions.systemAddon.update.enabled", false);
pref("media.gmp-provider.enabled", false);
