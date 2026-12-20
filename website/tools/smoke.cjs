// Run against a staged preview or the public Pages URL. No game packages are fetched.
const { chromium } = require("playwright");
const assert = require("node:assert/strict");
const releaseData = require("../data/releases.json");
const base = new URL(process.argv[2] || "http://127.0.0.1:8080/RiskConsole/");
const api = releaseData.api + "*";
const sizes = [[320,640],[390,844],[844,390],[768,1024],[1024,768],[1920,1080],[2560,1440]];
const pages = ["index","features","commanders","cities","gallery","downloads","roadmap","docs","404"];
const ready = {
  index: ".hero-select a", commanders: "[data-commander-list] button", cities: ".city-list button",
  gallery: "[data-gallery] button", downloads: "#ios", roadmap: "[data-roadmap] article"
};

async function visit(page, name, hash = "") {
  const result = await page.goto(new URL(name + ".html" + hash,base).href);
  assert.equal(result.status(), 200, name + " HTTP status");
  await page.waitForSelector(ready[name] || "main h1");
  await page.evaluate(() => document.fonts.ready);
}

async function layouts(page) {
  for (const name of pages) {
    await visit(page,name);
    if (name === "downloads") await page.locator("details").evaluateAll(rows => rows.forEach(row => row.open = true));
    await page.evaluate(() => Promise.all([...document.images].filter(img => img.src).map(img => {
      img.loading = "eager";
      return img.decode().catch(() => { throw Error("Broken image " + img.src); });
    })));
    for (const [width,height] of sizes) {
      await page.setViewportSize({width,height});
      const overflow = await page.evaluate(() => document.documentElement.scrollWidth - innerWidth);
      assert.equal(overflow,0,name + " overflow at " + width);
      const collision = await page.evaluate(() => {
        const brand = document.querySelector(".brand strong").getBoundingClientRect();
        const next = [...document.querySelectorAll(".nav-toggle,.site-nav,.nav-download")].find(e => e.offsetWidth);
        return brand.right > next.getBoundingClientRect().left;
      });
      assert.ok(!collision, name + " header at " + width);
    }
    console.log("Layout and images:", name, sizes.length, "viewports");
  }
}

async function playback(page) {
  await page.setViewportSize({width:390,height:844});
  await visit(page, "index");
  await page.keyboard.press("Tab");
  assert.ok(await page.locator(".skip-link:focus").count());
  await page.click(".nav-toggle");
  assert.ok(await page.isVisible(".site-nav"));
  await page.keyboard.press("Escape");
  assert.ok(!await page.isVisible(".site-nav"));
  assert.ok(await page.evaluate(() => document.querySelector("video").paused &&
    !performance.getEntriesByType("resource").some(x => x.name.endsWith(".mp4"))));
  await page.click('[data-hero-step="1"]');
  assert.equal(await page.locator(".hero-select a").getAttribute("href"), "commanders.html#rojas");
  await page.click("[data-play]");
  await page.waitForFunction(() => document.querySelector("video").currentTime > 0.05);
  await page.evaluate(() => {
    const video = document.querySelector("video");
    video.pause();
    video.textTracks[0].mode = "showing";
  });
  await page.waitForFunction(() => document.querySelector("video").textTracks[0].cues?.length > 0);
  await visit(page, "commanders", "#vale");
  assert.equal(await page.textContent("[data-commander-name]"),"Anika Vale");
  assert.equal(await page.locator("video,canvas").count(),0);
  for (const button of ["[data-animate]", "[data-idle]"]) {
    await page.click(button);
    await page.waitForFunction(() => document.querySelector("video").currentTime > 0);
  }
  await page.locator(".roster-list button[aria-pressed=true]").press("ArrowRight");
  assert.equal(new URL(page.url()).hash,"#rojas");
  for (const button of await page.locator(".roster-list button").all()) {
    await button.click();
    if (new URL(page.url()).hash === "#vale") continue;
    await page.click("[data-animate]");
    await page.waitForSelector("canvas[data-pose]");
    await page.click("[data-animate]");
    assert.equal(await page.locator("canvas").count(),0);
  }
  console.log("Menu, skip link, hero, trailer captions, ten commanders and playback passed");
}

async function viewers(page) {
  for (const [name,button] of [["cities",".zoom"], ["gallery","[data-gallery] button"]]) {
    await visit(page,name,name === "cities" ? "#hamburg" : "");
    if (name === "cities") {
      assert.match(await page.textContent("[data-city-name]"), /Hamburg/);
      await page.locator(".city-list button[aria-pressed=true]").press("ArrowRight");
      assert.match(page.url(),/#port-meridian$/);
    } else {
      for (const filter of await page.locator("[data-filter]").all()) {
        await filter.click();
        assert.ok(await page.locator(button).count(),await filter.textContent());
      }
    }
    const first = page.locator(button).first();
    await first.click();
    const img = page.locator("dialog[open] img");
    const src = await img.getAttribute("src");
    await page.keyboard.press("ArrowRight");
    assert.notEqual(await img.getAttribute("src"),src);
    await img.evaluate(node => {
      for (const [type, clientX] of [["touchstart",40],["touchend",220]]) {
        const touch = new Touch({identifier:1,target:node,clientX,clientY:110});
        node.dispatchEvent(new TouchEvent(type, {bubbles:true,touches:[touch],changedTouches:[touch]}));
      }
    });
    assert.equal(await img.getAttribute("src"),src);
    await page.keyboard.press("Escape");
    await page.waitForSelector("dialog",{state:"hidden"});
    await page.waitForSelector(button + ":focus");
  }
  console.log("Cities, filters, swipe, arrows, Escape and focus return passed");
}

async function downloads(page) {
  await page.route(api, route => route.fulfill({status:503,body:"Offline"}));
  await visit(page,"downloads","#android");
  await page.waitForFunction(() => document.querySelector("[data-release-status]").textContent.includes("saved"));
  for (const [id, build] of Object.entries(releaseData.fallback)) {
    assert.equal(await page.getAttribute("#" + id + " .button","href"),build.url);
    assert.ok((await page.textContent("#" + id + " code")).includes(build.sha256));
  }
  await page.unroute(api);
  const fake = (v, time) => ({
    tag_name:"mobile-v" + v, prerelease:true, published_at:time,
    assets:[{state:"uploaded",name:"RiskConsole-" + v + "-Android.apk",size:1024}]
  });
  await page.route(api, route => route.fulfill({json:[fake("0.3","2026-12-19"),fake("0.4","2027-01-01")]}));
  await visit(page,"downloads");
  await page.waitForSelector('#android .button[href*="mobile-v0.4"]');
  assert.equal(await page.locator("#android code").count(),0,"stale checksum");
  for (const id of ["windowsStable","windowsPreview","ios"]) {
    assert.equal(await page.getAttribute("#" + id + " .button","href"),releaseData.fallback[id].url);
  }
  console.log("Unavailable API, new Android release, independent packages and checksums passed");
}

(async () => {
  const browser = await chromium.launch({executablePath:process.env.CHROMIUM});
  try {
    const page = await browser.newPage({reducedMotion:"reduce",hasTouch:true});
    page.setDefaultTimeout(15000);
    const errors = [];
    page.on("pageerror", err => errors.push(err.message));
    page.on("response", r => {
      if (r.url().startsWith(base.href) && r.status() >= 400) errors.push(r.status() + " " + r.url());
    });
    await layouts(page);
    await playback(page);
    await viewers(page);
    await downloads(page);
    assert.deepEqual(errors,[]);
    console.log("Passed",base.href);
  } finally {
    await browser.close();
  }
})().catch(err => { console.error(err); process.exitCode = 1; });
