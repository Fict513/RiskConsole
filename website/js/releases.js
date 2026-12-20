// Resolve each package separately. A new release might only update one platform.
(function () {
  const root = document.querySelector("[data-releases]");
  if (!root) return;
  const grid = root.querySelector("[data-release-grid]");
  const status = root.querySelector("[data-release-status]");
  const repo = "https://github.com/Fict513/RiskConsole/releases";
  const windows = /^RiskConsole-.*Windows-x64\.zip$/i;
  const builds = {
    windowsStable: {
      title: "Windows x64", file: windows, preview: false,
      requirements: "The stable edition for 64-bit Windows.",
      install: "Extract the whole ZIP and run RiskConsole.exe. Keep boards, cities, commanders and media beside the executable."
    },
    windowsPreview: {
      title: "Windows x64", file: windows, preview: true,
      requirements: "Try the preview features on 64-bit Windows.",
      install: "Extract the ZIP into a separate folder and run RiskConsole.exe. Keep all four data folders together."
    },
    android: {
      title: "Android", file: /^RiskConsole(?:-[\d.]+(?:-[\w.]+)?)?-Android\.apk$/i,
      requirements: "Signed APK for Android 9 or newer.",
      install: "Open the APK on your device. Android may ask you to allow installs from your browser or file manager. The 0.3 app installs alongside 0.2 with separate saves."
    },
    ios: {
      title: "iPhone & iPad", file: /^RiskConsole(?:-[\d.]+(?:-[\w.]+)?)?-iOS\.zip$/i,
      requirements: "Xcode project for iOS 16 or newer. Requires a Mac.",
      install: "Extract on a Mac and open RiskConsole.xcodeproj. Choose an iOS simulator or sign with your development team for a device. The ZIP contains the game data."
    }
  };

  function latest(releases, build, fallback) {
    for (const release of releases) {
      if (release.draft || !Array.isArray(release.assets)) continue;
      const mobile = build.preview === undefined;
      if (mobile ? !/^mobile-v\d/.test(release.tag_name)
                 : (!/^v\d/.test(release.tag_name) || release.prerelease !== build.preview)) continue;
      const available = release.assets.filter(a => a.state === "uploaded" && a.size > 0);
      const asset = available.find(a => build.file.test(a.name) && !/debug/i.test(a.name));
      if (!asset) continue;
      const notesUrl = repo + "/tag/" + encodeURIComponent(release.tag_name);
      const fileBase = repo + "/download/" + encodeURIComponent(release.tag_name) + "/";
      const sha256 = /^sha256:[a-f0-9]{64}$/i.test(asset.digest) ? asset.digest.slice(7) : "";
      return {
        tag: release.tag_name, published: release.published_at, prerelease: release.prerelease,
        asset: asset.name, size: asset.size, url: fileBase + encodeURIComponent(asset.name),
        notesUrl, sha256,
        checksums: available.some(a => a.name === "SHA256SUMS.txt") ? fileBase + "SHA256SUMS.txt" : ""
      };
    }
    return fallback;
  }

  function card(id, item) {
    const build = builds[id];
    const article = document.createElement("article");
    article.id = id;
    article.className = "download-card";
    const size = item.size < 1e9 ? Math.round(item.size/1e6) + " MB" : (item.size/1e9).toFixed(2) + " GB";
    const date = new Date(item.published).toLocaleDateString("en-GB", {day:"numeric",month:"short",year:"numeric",timeZone:"UTC"});
    article.innerHTML = `
      <span class="badge ${item.prerelease ? "preview" : "stable"}">${item.prerelease ? "Preview" : "Stable"}</span>
      <h2>${build.title}</h2>
      <p class="version"></p>
      <p>${build.requirements}</p>
      <div class="button-row"><a class="button button-primary"></a><a class="notes">Release notes</a></div>
      <details><summary>How to install</summary><p>${build.install}</p></details>
      <details><summary>Verify download</summary><p class="filename"></p></details>`;
    article.querySelector(".version").textContent = [item.tag,date,size].join("  ·  ");
    const download = article.querySelector(".button");
    download.href = item.url;
    download.textContent = id === "ios" ? "Get Xcode project" : id === "android" ? "Download APK" : "Download ZIP";
    download.setAttribute("aria-label", download.textContent + " · " + build.title + " " + item.tag);
    article.querySelector(".notes").href = item.notesUrl;
    const file = article.querySelector(".filename");
    file.textContent = item.asset;
    if (item.sha256) {
      const code = document.createElement("code");
      code.textContent = "SHA-256 " + item.sha256;
      file.after(code);
    }
    const link = document.createElement("a");
    link.href = item.checksums || item.notesUrl;
    link.textContent = item.checksums ? "SHA-256 checksum file" : "View release details";
    file.parentElement.append(link);
    return article;
  }

  async function load() {
    const meta = await fetch("data/releases.json").then(r => r.json());
    const cards = new Map();
    for (const key of Object.keys(builds)) {
      const article = card(key, meta.fallback[key]);
      grid.append(article);
      cards.set(key, article);
    }
    const target = cards.get(location.hash.slice(1));
    if (target) target.scrollIntoView({behavior:"instant"});
    status.textContent = "";
    const controller = new AbortController();
    const timeout = setTimeout(() => controller.abort(), 6000);
    try {
      const response = await fetch(meta.api + "?per_page=100", {signal:controller.signal});
      if (!response.ok) throw Error("GitHub unavailable");
      const releases = (await response.json()).sort((a,b) => Date.parse(b.published_at) - Date.parse(a.published_at));
      for (const [key,article] of cards) {
        const item = latest(releases, builds[key], meta.fallback[key]);
        // Keep keyboard focus and expanded details when metadata arrives.
        if (item === meta.fallback[key]) continue;
        const updated = card(key,item);
        if (updated.innerHTML === article.innerHTML) continue;
        for (const [i,detail] of [...article.querySelectorAll("details")].entries()) {
          updated.querySelectorAll("details")[i].open = detail.open;
        }
        const selector = "a,summary";
        const focus = [...article.querySelectorAll(selector)].indexOf(document.activeElement);
        article.replaceWith(updated);
        if (focus >= 0) updated.querySelectorAll(selector)[focus].focus({preventScroll:true});
      }
    } catch {
      status.textContent = "Showing saved download links. Check GitHub Releases for newer builds.";
    } finally {
      clearTimeout(timeout);
    }
  }
  load().catch(() => {
    const link = document.createElement("a");
    link.href = repo;
    link.textContent = "Get all downloads on GitHub Releases";
    status.replaceChildren(link);
  });
})();
