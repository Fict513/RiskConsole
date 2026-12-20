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
    index = (next + cities.length) % cities.length;
    const city = cities[index];
    list.querySelectorAll("button").forEach(function (button, i) {
      button.setAttribute("aria-selected", i === index ? "true" : "false");
    });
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
    regions.innerHTML = city.regions.map(function (region) { return "<li>" + region + "</li>"; }).join("");
    note.textContent = city.note || (city.campaign ? "Campaign city." : "Available in local matches.");
  }

  root.querySelector("[data-prev]").addEventListener("click", function () { show(index - 1); });
  root.querySelector("[data-next]").addEventListener("click", function () { show(index + 1); });
  document.addEventListener("keydown", function (event) {
    if (event.key === "ArrowLeft" && root.matches(":hover, :focus-within")) show(index - 1);
    if (event.key === "ArrowRight" && root.matches(":hover, :focus-within")) show(index + 1);
  });

  function openCityImage(source, caption) {
    const lightbox = document.querySelector("[data-city-lightbox]");
    if (!lightbox) return;
    lightbox.querySelector("img").src = source.src;
    lightbox.querySelector("img").alt = source.alt;
    lightbox.querySelector("figcaption").textContent = caption;
    lightbox.classList.add("open");
  }

  image.addEventListener("click", function () {
    openCityImage(image, cities[index].name + " battlefield overview");
  });
  if (close) {
    close.addEventListener("click", function () {
      openCityImage(close, cities[index].name + " close 3D view");
    });
  }

  fetch("data/cities.json").then(function (response) { return response.json(); }).then(function (data) {
    cities = data;
    list.innerHTML = cities.map(function (city, i) {
      return '<button type="button" data-index="' + i + '"><span><strong>' + city.name + "</strong><br><small>" + city.districts + " districts</small></span></button>";
    }).join("");
    list.addEventListener("click", function (event) {
      const button = event.target.closest("button[data-index]");
      if (button) show(Number(button.getAttribute("data-index")));
    });
    show(0);
  });
})();
