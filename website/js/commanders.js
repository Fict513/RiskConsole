(function () {
  const root = document.querySelector("[data-commanders]");
  if (!root) return;

  const list = root.querySelector("[data-commander-list]");
  const portrait = root.querySelector("[data-commander-portrait]");
  const name = root.querySelector("[data-commander-name]");
  const faction = root.querySelector("[data-commander-faction]");
  const ability = root.querySelector("[data-commander-ability]");
  const help = root.querySelector("[data-commander-help]");
  const playstyle = root.querySelector("[data-commander-playstyle]");
  const animation = root.querySelector("[data-commander-animation]");
  let commanders = [];
  let index = 0;

  function show(next) {
    index = (next + commanders.length) % commanders.length;
    const commander = commanders[index];
    list.querySelectorAll("button").forEach(function (button, i) {
      button.setAttribute("aria-selected", i === index ? "true" : "false");
    });
    name.textContent = commander.name;
    const idleButton = root.querySelector("[data-idle]");
    if (idleButton) idleButton.hidden = commander.id !== "vale";
    faction.textContent = commander.faction + " · " + commander.role;
    ability.textContent = commander.ability;
    help.textContent = commander.help;
    playstyle.textContent = commander.playstyle;
    portrait.innerHTML = "";
    if (commander.animation === "recorded" && commander.selection && !window.matchMedia("(prefers-reduced-motion: reduce)").matches) {
      const video = document.createElement("video");
      video.src = commander.selection;
      video.poster = commander.portrait;
      video.muted = true;
      video.playsInline = true;
      video.controls = true;
      video.setAttribute("aria-label", commander.name + " selection animation");
      portrait.appendChild(video);
      animation.textContent = "Recorded selection clip. Use the idle control to play the looping portrait.";
    } else {
      const img = document.createElement("img");
      img.src = commander.portrait;
      img.alt = commander.name + ", " + commander.faction;
      portrait.appendChild(img);
      animation.textContent = commander.animation === "recorded"
        ? "Still portrait shown because reduced motion is enabled."
        : "Illustrated portrait. In mobile 0.3 the other nine commanders use animated ink portraits. Windows 1.6-rc1 records Vale's selection and idle clips.";
    }
  }

  root.querySelector("[data-prev]").addEventListener("click", function () { show(index - 1); });
  root.querySelector("[data-next]").addEventListener("click", function () { show(index + 1); });
  const idle = root.querySelector("[data-idle]");
  if (idle) {
    idle.addEventListener("click", function () {
      const commander = commanders[index];
      if (!commander || !commander.idle) return;
      portrait.innerHTML = "";
      const video = document.createElement("video");
      video.src = commander.idle;
      video.poster = commander.portrait;
      video.muted = true;
      video.loop = true;
      video.playsInline = true;
      video.controls = true;
      video.setAttribute("aria-label", commander.name + " idle animation");
      portrait.appendChild(video);
    });
  }

  document.addEventListener("keydown", function (event) {
    if (!root.contains(document.activeElement) && document.activeElement !== document.body) return;
    if (event.key === "ArrowLeft") show(index - 1);
    if (event.key === "ArrowRight") show(index + 1);
  });

  fetch("data/commanders.json").then(function (response) { return response.json(); }).then(function (data) {
    commanders = data;
    list.innerHTML = commanders.map(function (commander, i) {
      return '<button type="button" role="option" data-index="' + i + '">' +
        '<img src="' + commander.portrait + '" alt="">' +
        "<span><strong>" + commander.name + "</strong><br><small>" + commander.faction + "</small></span></button>";
    }).join("");
    list.addEventListener("click", function (event) {
      const button = event.target.closest("button[data-index]");
      if (button) show(Number(button.getAttribute("data-index")));
    });
    show(0);
  });
})();
