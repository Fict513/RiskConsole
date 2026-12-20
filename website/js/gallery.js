(function () {
  const grid = document.querySelector("[data-gallery]");
  if (!grid) return;

  const filters = document.querySelector("[data-gallery-filters]");
  const lightbox = document.querySelector("[data-lightbox]");
  const image = lightbox.querySelector("img");
  const caption = lightbox.querySelector("figcaption");
  let items = [];
  let visible = [];
  let index = 0;
  let touchX = null;

  function currentFilter() {
    const pressed = filters && filters.querySelector("[aria-pressed='true']");
    return pressed ? pressed.getAttribute("data-filter") : "All";
  }

  function render() {
    const filter = currentFilter();
    visible = items.filter(function (item) {
      return filter === "All" || item.categories.indexOf(filter) !== -1;
    });
    grid.innerHTML = visible.map(function (item, i) {
      return '<button type="button" data-index="' + i + '">' +
        '<img src="' + item.src + '" alt="' + item.alt + '" loading="lazy" width="640" height="400">' +
        "<span>" + item.caption + "</span></button>";
    }).join("");
  }

  function open(i) {
    if (!visible.length) return;
    index = (i + visible.length) % visible.length;
    const item = visible[index];
    image.src = item.full || item.src;
    image.alt = item.alt;
    caption.textContent = item.caption;
    lightbox.classList.add("open");
    lightbox.querySelector("[data-close]").focus();
  }

  function close() {
    lightbox.classList.remove("open");
  }

  filters && filters.addEventListener("click", function (event) {
    const button = event.target.closest("button[data-filter]");
    if (!button) return;
    filters.querySelectorAll("button").forEach(function (node) {
      node.setAttribute("aria-pressed", node === button ? "true" : "false");
    });
    render();
  });

  grid.addEventListener("click", function (event) {
    const button = event.target.closest("button[data-index]");
    if (button) open(Number(button.getAttribute("data-index")));
  });

  lightbox.addEventListener("click", function (event) {
    if (event.target === lightbox || event.target.closest("[data-close]")) close();
    if (event.target.closest("[data-prev]")) open(index - 1);
    if (event.target.closest("[data-next]")) open(index + 1);
  });

  document.addEventListener("keydown", function (event) {
    if (!lightbox.classList.contains("open")) return;
    if (event.key === "Escape") close();
    if (event.key === "ArrowLeft") open(index - 1);
    if (event.key === "ArrowRight") open(index + 1);
  });

  lightbox.addEventListener("touchstart", function (event) {
    touchX = event.changedTouches[0].clientX;
  }, { passive: true });
  lightbox.addEventListener("touchend", function (event) {
    if (touchX == null) return;
    const delta = event.changedTouches[0].clientX - touchX;
    if (Math.abs(delta) > 40) open(index + (delta < 0 ? 1 : -1));
    touchX = null;
  });

  fetch("data/gallery.json").then(function (response) { return response.json(); }).then(function (data) {
    items = data;
    render();
  });
})();
