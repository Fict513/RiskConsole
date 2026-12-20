(function () {
  const toggle = document.querySelector(".nav-toggle");
  const nav = document.querySelector(".site-nav");
  if (toggle && nav) {
    toggle.addEventListener("click", function () {
      const open = nav.classList.toggle("open");
      toggle.setAttribute("aria-expanded", open ? "true" : "false");
    });
    nav.querySelectorAll("a").forEach(function (link) {
      link.addEventListener("click", function () {
        nav.classList.remove("open");
        toggle.setAttribute("aria-expanded", "false");
      });
    });
  }

  const page = document.body.getAttribute("data-page");
  document.querySelectorAll(".site-nav a[data-nav]").forEach(function (link) {
    if (link.getAttribute("data-nav") === page) {
      link.setAttribute("aria-current", "page");
    }
  });

  document.querySelectorAll("video[data-trailer]").forEach(function (video) {
    video.muted = true;
    video.addEventListener("play", function () {
      document.querySelectorAll("video[data-trailer]").forEach(function (other) {
        if (other !== video) other.pause();
      });
    });
  });
})();
