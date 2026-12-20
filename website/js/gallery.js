(function () {
  const grid = document.querySelector("[data-gallery]");
  if (!grid) return;

  const filters = document.querySelector("[data-gallery-filters]");
  const lightbox = document.querySelector("[data-lightbox]");
  let items = [];
  let visible = [];
  const open = imageViewer(lightbox);

  function currentFilter() {
    const pressed = filters && filters.querySelector("[aria-pressed='true']");
    return pressed ? pressed.getAttribute("data-filter") : "All";
  }

  function render() {
    const filter = currentFilter();
    visible = items.filter(function (item) {
      return filter === "All" || item.categories.indexOf(filter) !== -1;
    });
    grid.replaceChildren(...visible.map((item, i) => {
      const button = document.createElement("button");
      button.type = "button";
      button.dataset.index = i;
      const img = new Image(640,400);
      img.loading = "lazy";
      img.alt = item.alt;
      img.src = item.src;
      const caption = document.createElement("span");
      caption.textContent = item.caption;
      button.append(img,caption);
      return button;
    }));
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
    if (button) open(visible, Number(button.dataset.index), button);
  });

  fetch("data/gallery.json").then(function (response) { return response.json(); }).then(function (data) {
    items = data;
    render();
  }).catch(() => { grid.textContent = "The gallery could not load. Please reload the page."; });
})();
