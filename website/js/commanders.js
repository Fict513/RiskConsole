(function () {
  const root = document.querySelector("[data-commanders]");
  const list = root.querySelector("[data-commander-list]");
  const stage = root.querySelector("[data-commander-portrait]");
  const play = root.querySelector("[data-animate]");
  const idle = root.querySelector("[data-idle]");
  const status = root.querySelector("[data-commander-animation]");
  let cards = [], index = 0, active = null, generation = 0, loaded;

  // Load the game's own renderer and portrait sheet only on a play request.
  function loadInk() {
    if (!loaded) {
      window.inkURL = "assets/images/commanders-ink.png";
      loaded = new Promise((resolve, reject) => {
        const script = document.createElement("script");
        script.onload = resolve;
        script.onerror = reject;
        script.src = "js/portraits.js";
        document.head.append(script);
      });
    }
    return loaded;
  }

  function still() {
    generation++;
    active?.destroy();
    active = null;
    const card = cards[index];
    const img = new Image();
    img.src = card.portrait;
    img.alt = card.name + ", " + card.faction;
    stage.replaceChildren(img);
    play.disabled = false;
    play.textContent = card.selection ? "Play selection" : "Play animation";
    idle.hidden = !card.idle;
    status.textContent = "";
  }

  function show(next) {
    if (!cards.length) return;
    index = (next + cards.length) % cards.length;
    const card = cards[index];
    history.replaceState(null, "", "#" + card.id);
    for (const [i,button] of [...list.children].entries()) {
      button.setAttribute("aria-pressed", i === index);
    }
    for (const key of ["name", "ability", "help", "playstyle"]) {
      root.querySelector("[data-commander-" + key + "]").textContent = card[key];
    }
    root.querySelector("[data-commander-faction]").textContent = card.faction + " · " + card.role;
    still();
  }

  function clip(loop) {
    still();
    const card = cards[index];
    const video = document.createElement("video");
    video.src = loop ? card.idle : card.selection;
    video.poster = card.portrait;
    video.controls = video.muted = video.playsInline = true;
    video.loop = loop;
    video.setAttribute("aria-label", card.name + (loop ? " idle animation" : " selection animation"));
    stage.replaceChildren(video);
    video.play().catch(() => {
      if (video.isConnected) status.textContent = "Use the video controls to start playback.";
    });
  }

  play.onclick = async () => {
    const card = cards[index];
    if (card.selection) return clip(false);
    if (active) return still();
    const request = generation;
    play.disabled = true;
    status.textContent = "Loading portrait…";
    try {
      await loadInk();
      await ink.decode();
      if (request !== generation) return;
      active = inkPerformance(stage, card.card);
      if (!active) throw Error("WebGL 2 unavailable");
      active.pause(document.hidden);
      play.textContent = "Stop animation";
      status.textContent = "";
    } catch {
      if (request === generation) status.textContent = "Animation unavailable here. Try a browser with WebGL 2 enabled.";
    } finally {
      if (request === generation) play.disabled = false;
    }
  };
  document.addEventListener("visibilitychange", () => {
    active?.pause(document.hidden);
    if (document.hidden) stage.querySelector("video")?.pause();
  });
  idle.onclick = () => clip(true);
  root.querySelector("[data-prev]").onclick = () => show(index - 1);
  root.querySelector("[data-next]").onclick = () => show(index + 1);
  root.addEventListener("keydown", e => {
    if (!cards.length || e.target.tagName === "VIDEO" || !["ArrowLeft","ArrowRight"].includes(e.key)) return;
    e.preventDefault();
    show(index + (e.key === "ArrowLeft" ? -1 : 1));
    list.children[index].focus();
  });

  fetch("data/commanders.json").then(r => r.json()).then(data => {
    cards = data;
    cards.forEach((card,i) => {
      const button = document.createElement("button");
      button.type = "button";
      button.setAttribute("aria-label", card.name + ", " + card.faction);
      button.title = card.name;
      const img = new Image();
      img.src = card.portrait;
      img.alt = "";
      const label = document.createElement("span");
      label.textContent = card.name;
      button.append(img,label);
      button.onclick = () => show(i);
      list.append(button);
    });
    show(Math.max(0,cards.findIndex(card => card.id === location.hash.slice(1))));
  }).catch(() => { list.textContent = "The roster could not load. Please reload the page."; });
})();
