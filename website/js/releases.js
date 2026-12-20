(function () {
  const roots = document.querySelectorAll("[data-releases]");
  if (!roots.length) return;

  function formatSize(bytes) {
    if (!bytes && bytes !== 0) return "Size unavailable";
    if (bytes >= 1000000000) return (bytes / 1000000000).toFixed(2) + " GB";
    return Math.round(bytes / 1000000) + " MB";
  }

  function formatDate(value) {
    if (!value) return "Date unavailable";
    const date = new Date(value);
    if (Number.isNaN(date.getTime())) return value;
    return date.toLocaleDateString("en-GB", { day: "numeric", month: "short", year: "numeric", timeZone: "UTC" });
  }

  function assetByName(release, names) {
    const assets = (release && release.assets) || [];
    for (const name of names) {
      const found = assets.find(function (asset) { return asset.name === name; });
      if (found) return found;
    }
    return null;
  }

  function windowsZip(release) {
    return ((release && release.assets) || []).find(function (asset) {
      return /RiskConsole-.*Windows-x64\.zip$/i.test(asset.name);
    }) || null;
  }

  function pickLatest(releases, predicate) {
    return releases.find(predicate) || null;
  }

  function fromRelease(release, asset, extras) {
    if (!release || !asset) return null;
    const checksum = assetByName(release, ["SHA256SUMS.txt"]);
    return {
      tag: release.tag_name,
      name: release.name || release.tag_name,
      published: release.published_at,
      prerelease: !!release.prerelease,
      notesUrl: release.html_url,
      notes: release.body || "",
      asset: asset.name,
      size: asset.size,
      sha256: (asset.digest || "").replace(/^sha256:/, "") || (extras && extras.sha256) || "",
      url: asset.browser_download_url,
      checksums: checksum ? checksum.browser_download_url : (extras && extras.checksums) || ""
    };
  }

  function classify(releases, fallback) {
    const windowsStableRelease = pickLatest(releases, function (release) {
      return !release.prerelease && !release.draft && /^v\d/.test(release.tag_name) && windowsZip(release);
    });
    const windowsPreviewRelease = pickLatest(releases, function (release) {
      return release.prerelease && !release.draft && /^v\d/.test(release.tag_name) && windowsZip(release);
    });
    const androidRelease = pickLatest(releases, function (release) {
      return !release.draft && /^mobile-v/.test(release.tag_name) && assetByName(release, ["RiskConsole-0.3-Android.apk", "RiskConsole-Android.apk"]);
    }) || pickLatest(releases, function (release) {
      return !release.draft && /^mobile-v/.test(release.tag_name) && ((release.assets || []).some(function (asset) { return /\.apk$/i.test(asset.name); }));
    });
    const iosRelease = pickLatest(releases, function (release) {
      return !release.draft && /^mobile-v/.test(release.tag_name) && assetByName(release, ["RiskConsole-iOS.zip"]);
    });

    const androidAsset = androidRelease && (
      assetByName(androidRelease, ["RiskConsole-0.3-Android.apk"]) ||
      (androidRelease.assets || []).find(function (asset) { return /\.apk$/i.test(asset.name); })
    );

    return {
      windowsStable: fromRelease(windowsStableRelease, windowsZip(windowsStableRelease), fallback.windowsStable) || fallback.windowsStable,
      windowsPreview: fromRelease(windowsPreviewRelease, windowsZip(windowsPreviewRelease), fallback.windowsPreview) || fallback.windowsPreview,
      android: fromRelease(androidRelease, androidAsset, fallback.android) || fallback.android,
      ios: fromRelease(iosRelease, assetByName(iosRelease, ["RiskConsole-iOS.zip"]), fallback.ios) || fallback.ios
    };
  }

  function card(title, item, kind, requirements) {
    const checksum = item.sha256
      ? "<p><strong>SHA-256</strong><br><code>" + item.sha256 + "</code></p>"
      : "";
    const sums = item.checksums
      ? '<p><a href="' + item.checksums + '">SHA-256 checksum file</a></p>'
      : (item.tag === "v1.5"
        ? '<p><a href="' + item.notesUrl + '">Checksum published in the release notes</a></p>'
        : "");
    return (
      '<article class="download-card">' +
        '<span class="badge ' + (item.prerelease ? "preview" : "stable") + '">' + (item.prerelease ? "Preview" : "Stable") + "</span>" +
        "<h3>" + title + "</h3>" +
        "<p><strong>" + (item.name || item.tag) + "</strong></p>" +
        "<p>Version " + item.tag + " · " + formatDate(item.published) + " · " + formatSize(item.size) + "</p>" +
        "<p>" + requirements + "</p>" +
        '<div class="button-row"><a class="button button-primary" href="' + item.url + '">Download ' + item.asset + "</a>" +
        '<a class="button button-secondary" href="' + item.notesUrl + '">Release notes</a></div>' +
        checksum + sums +
        '<details><summary>Installation</summary><div>' + kind + "</div></details>" +
      "</article>"
    );
  }

  function render(target, data, source) {
    const status = target.querySelector("[data-release-status]");
    const grid = target.querySelector("[data-release-grid]");
    if (status) {
      status.textContent = source === "api"
        ? "Release information loaded from the public GitHub Releases API."
        : "GitHub Releases API unavailable. Showing verified fallback download links.";
    }
    if (!grid) return;
    grid.innerHTML =
      card("Windows x64", data.windowsStable, "<p>Extract the entire ZIP and run RiskConsole.exe. Keep boards, cities, commanders and media beside the executable. The Source code archives omit the maps and media required to play.</p>", "Windows x64. This is the latest stable Windows release.") +
      card("Windows x64 preview", data.windowsPreview, "<p>Extract the entire ZIP and run RiskConsole.exe. This preview adds Anika Vale's selection and idle animation and identifies itself as 1.6-rc1.</p>", "Windows x64 preview. Not the stable release.") +
      card("Android", data.android, "<p>Open the signed APK on the device. Android may ask you to allow installation from the browser or file manager. The 0.3 app installs alongside 0.2 with separate saves.</p>", "Android 9 or newer. Signed APK, not a Google Play listing.") +
      card("iPhone and iPad", data.ios, "<p>This download is an Xcode project, not an App Store or TestFlight build. Extract it on a Mac, open RiskConsole.xcodeproj, and sign the app for a device. A simulator build does not require a paid distribution channel.</p>", "iOS 16 or newer. Requires a Mac, Xcode and device signing.");
  }

  async function load() {
    const meta = await fetch("data/releases.json").then(function (response) { return response.json(); });
    let data = meta.fallback;
    let source = "fallback";
    try {
      const response = await fetch(meta.api, { headers: { Accept: "application/vnd.github+json" } });
      if (!response.ok) throw new Error("Release API " + response.status);
      const releases = await response.json();
      data = classify(releases, meta.fallback);
      source = "api";
    } catch (error) {
      source = "fallback";
    }
    roots.forEach(function (root) { render(root, data, source); });
    document.querySelectorAll("[data-latest-stable]").forEach(function (node) {
      node.textContent = data.windowsStable.tag + " · " + formatDate(data.windowsStable.published);
    });
  }

  load();
})();
