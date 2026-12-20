// Both galleries use a native dialog so the background is inert and Escape
// and keyboard focus work in the same way on both pages.
function imageViewer(dialog) {
  const picture = dialog.querySelector("img");
  const caption = dialog.querySelector("figcaption");
  let images = [], index = 0, start, trigger;

  function show(next) {
    index = (next + images.length) % images.length;
    const item = images[index];
    picture.src = item.full || item.src;
    picture.alt = item.alt;
    caption.textContent = (index + 1) + " / " + images.length + " · " + item.caption;
  }
  dialog.querySelector("[data-close]").onclick = () => dialog.close();
  dialog.querySelector("[data-next]").onclick = () => show(index + 1);
  dialog.querySelector("[data-prev]").onclick = () => show(index - 1);
  dialog.addEventListener("click", e => { if (e.target === dialog) dialog.close(); });
  dialog.addEventListener("close", () => trigger?.focus({preventScroll:true}));
  dialog.addEventListener("keydown", e => {
    if (e.key === "ArrowLeft" || e.key === "ArrowRight") {
      e.preventDefault();
      show(index + (e.key === "ArrowLeft" ? -1 : 1));
    }
  });
  dialog.addEventListener("touchstart", e => {
    start = e.touches.length === 1 ? e.touches[0] : null;
  }, {passive:true});
  dialog.addEventListener("touchend", e => {
    if (!start) return;
    const end = e.changedTouches[0];
    const dx = end.clientX - start.clientX;
    if (Math.abs(dx) > Math.max(44,Math.abs(end.clientY - start.clientY))) show(index + (dx < 0 ? 1 : -1));
    start = null;
  }, {passive:true});
  return (items, n, button) => {
    images = items;
    trigger = button;
    show(n);
    dialog.showModal();
  };
}
