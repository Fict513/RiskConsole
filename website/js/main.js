const toggle = document.querySelector(".nav-toggle");
const nav = document.querySelector(".site-nav");
function menu(open) {
  nav.classList.toggle("open", open);
  toggle.setAttribute("aria-expanded", String(open));
}
toggle.addEventListener("click", () => menu(!nav.classList.contains("open")));
document.addEventListener("click", e => {
  if (!toggle.contains(e.target)) menu(false);
});
document.addEventListener("keydown", e => {
  if (e.key === "Escape" && nav.classList.contains("open")) {
    menu(false);
    toggle.focus();
  }
});
document.querySelector(".site-header").addEventListener("focusout", e => {
  if (!e.currentTarget.contains(e.relatedTarget)) menu(false);
});
document.querySelector('[data-nav="' + document.body.dataset.page + '"]')?.setAttribute("aria-current","page");

const art = document.querySelector("[data-hero-art]");
if (art) {
  const controls = document.querySelector(".hero-select");
  const link = controls.querySelector("a");
  fetch("data/commanders.json").then(r => r.json()).then(cards => {
    let index = cards.findIndex(card => card.id === "vale");
    controls.hidden = false;
    for (const button of controls.querySelectorAll("button")) {
      button.addEventListener("click", () => {
        index = (index + Number(button.dataset.heroStep) + cards.length) % cards.length;
        const card = cards[index];
        art.src = card.id === "vale" ? "assets/images/vale-ink.jpg" : card.portrait;
        art.classList.toggle("square", card.id !== "vale");
        link.href = "commanders.html#" + card.id;
        link.querySelector("small").textContent = card.faction;
        link.querySelector("strong").textContent = card.name;
      });
    }
  }).catch(() => { controls.hidden = true; });
}
const trailer = document.querySelector("[data-trailer]");
document.querySelector("[data-play]")?.addEventListener("click", () => {
  trailer.focus({preventScroll:true});
  trailer.play().catch(() => { /* Native playback controls remain available. */ });
});
