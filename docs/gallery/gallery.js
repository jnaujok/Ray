// Ray release gallery: draws a version's releases. Used by the main page
// (index.html), which loads a version page's data into itself, and by each
// version page (versions/<version>.html) on its own.
const Gallery = (() => {
  const REPO = "https://github.com/jnaujok/Ray";
  const el = (tag, props = {}, kids = []) => { const n = Object.assign(document.createElement(tag), props); n.append(...kids); return n; };

  function openZoom(src, cap) {
    const zoom = document.getElementById("zoom");
    document.getElementById("zoom-img").src = src;
    document.getElementById("zoom-cap").textContent = cap;
    if (zoom.showModal) zoom.showModal();
  }
  document.addEventListener("DOMContentLoaded", () => {
    const zoom = document.getElementById("zoom");
    if (zoom) zoom.addEventListener("click", () => zoom.close());
  });
  if (document.readyState !== "loading") {
    const zoom = document.getElementById("zoom");
    if (zoom) zoom.addEventListener("click", () => zoom.close());
  }

    // The releases a version page holds, from its <script id="releases-data">.
  function readReleases(doc) {
    return JSON.parse(doc.getElementById("releases-data").textContent);
  }

    // Draws releases into host. base is put before image paths, which are
    // relative to the gallery folder ("../" on a version page, "" on the main page).
  function showReleases(releases, host, base) {
    host.replaceChildren();
    for (const r of releases) {
      const tag = r.v;
      const ref = tag.startsWith("0.") ? "v" + tag : tag;
      const meta = el("div", { className: "rel-meta" }, [
        el("span", { className: "ver", textContent: tag.replace("2026-alpha-", "alpha ") }),
        el("span", { className: "date", textContent: r.date }),
        (/^(2026-|0\.)/.test(tag) ? el("span", { className: "links" }, [
          el("a", { href: `${REPO}/tree/${ref}`, textContent: "Code at this tag", target: "_blank", rel: "noopener" }),
          el("a", { href: `${REPO}/blob/${ref}/CHANGELOG.md`, textContent: "Changelog", target: "_blank", rel: "noopener" }),
        ]) : el("span", { className: "links" })),
      ]);
      const body = el("div", { className: "rel-body" }, [el("p", { textContent: r.summary })]);
      if (r.shots.length) {
        const grid = el("div", { className: "shots" });
        for (const s of r.shots) {
          const src = base + s.src;
          let img;
          if (s.video) {
            // A film: plays in place, looping, with its controls.
            img = el("video", { src, controls: true, loop: true, muted: true, playsInline: true, preload: "metadata" });
            if (s.poster) img.poster = base + s.poster;
            img.setAttribute("aria-label", `${s.title}: ${s.cap}`);
          } else {
            img = el("img", { src, alt: `${s.title}: ${s.cap}`, loading: "lazy" });
            img.addEventListener("click", () => openZoom(src, `${s.title}. ${s.cap}`));
          }
          const cap = [el("b", { textContent: s.title + ". " }), s.cap];
          if (s.link) cap.push(" ", el("a", { href: /^[a-z]+:/i.test(s.link.url) ? s.link.url : base + s.link.url, textContent: s.link.text }));
          grid.append(el("figure", { className: s.wide ? "wide" : "" }, [img, el("figcaption", {}, cap)]));
        }
        body.append(grid);
      } else if (r.none) {
        body.append(el("p", { className: "loupe-note", textContent: r.none }));
      }
      host.append(el("article", { className: "release", id: "v" + tag.replace(/[^0-9a-z]+/gi, "-") }, [meta, body]));
    }
  }

  return { el, openZoom, readReleases, showReleases };
})();
