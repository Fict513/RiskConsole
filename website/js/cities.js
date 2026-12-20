(function () {
  const root = document.querySelector("[data-cities]");
  if (!root) return;

  const list = root.querySelector("[data-city-list]");
  const image = root.querySelector("[data-city-image]");
  const close = root.querySelector("[data-city-close]");
  const name = root.querySelector("[data-city-name]");
  const meta = root.querySelector("[data-city-meta]");
  const summary = root.querySelector("[data-city-summary]");
  const tactics = root.querySelector("[data-city-tactics]");
  const regions = root.querySelector("[data-city-regions]");
  const note = root.querySelector("[data-city-note]");
  let cities = [];
  let index = 0;

  function show(next) {
    if (!cities.length) return;
    index = (next + cities.length) % cities.length;
    const city = cities[index];
    list.querySelectorAll("button").forEach(function (button, i) {
      button.setAttribute("aria-pressed", i === index ? "true" : "false");
    });
    history.replaceState(null, "", "#" + city.id);
    image.src = city.overview;
    image.alt = city.name + " battlefield overview";
    if (close) {
      close.src = city.close;
      close.alt = city.name + " close 3D view of streets, buildings and water";
    }
    name.textContent = city.name;
    meta.textContent = city.districts + " districts · " + city.unlock;
    summary.textContent = city.summary;
    tactics.textContent = city.tactics;
    regions.replaceChildren(...city.regions.map(region => {
      const row = document.createElement("li");
      row.textContent = region;
      return row;
    }));
    note.textContent = city.note || (city.campaign ? "Campaign city." : "Available in local matches.");
  }

  root.querySelector("[data-prev]").addEventListener("click", function () { show(index - 1); });
  root.querySelector("[data-next]").addEventListener("click", function () { show(index + 1); });
  root.addEventListener("keydown", e => {
    if (!cities.length || !["ArrowLeft","ArrowRight"].includes(e.key)) return;
    e.preventDefault();
    show(index + (e.key === "ArrowLeft" ? -1 : 1));
    list.children[index].focus();
  });

  const view = imageViewer(document.querySelector("[data-lightbox]"));
  for (const [n,pic] of [image,close].entries()) {
    const button = pic.closest("button");
    button.onclick = () => {
      if (!cities.length) return;
      view([image, close].map(i => ({src:i.src, alt:i.alt, caption:i.alt})), n, button);
    };
  }

  fetch("data/cities.json").then(function (response) { return response.json(); }).then(function (data) {
    cities = data;
    cities.forEach((city, i) => {
      const button = document.createElement("button");
      button.type = "button";
      const title = document.createElement("strong");
      title.textContent = city.name;
      const info = document.createElement("small");
      info.textContent = city.districts + " districts";
      const label = document.createElement("span");
      label.append(title,document.createElement("br"),info);
      button.append(label);
      button.onclick = () => show(i);
      list.append(button);
    });
    show(Math.max(0, cities.findIndex(city => city.id === location.hash.slice(1))));
  }).catch(() => { list.textContent = "City maps could not load. Please reload the page."; });
})();
