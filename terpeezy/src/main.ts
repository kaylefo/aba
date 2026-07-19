import "./style.css";
import gsap from "gsap";
import { ScrollTrigger } from "gsap/ScrollTrigger";
import { FluidField } from "./fluid";

gsap.registerPlugin(ScrollTrigger);

const reducedMotion = window.matchMedia("(prefers-reduced-motion: reduce)").matches;

/* ——— Age gate ——— */
const gate = document.querySelector<HTMLElement>("#age-gate");
const yes = document.querySelector<HTMLButtonElement>("#age-yes");
const no = document.querySelector<HTMLButtonElement>("#age-no");

const unlock = () => {
  gate?.classList.add("is-gone");
  document.body.classList.remove("is-locked");
  sessionStorage.setItem("terpeezy-age", "1");
};

if (sessionStorage.getItem("terpeezy-age") === "1") {
  gate?.classList.add("is-gone");
} else {
  document.body.classList.add("is-locked");
}

yes?.addEventListener("click", unlock);
no?.addEventListener("click", () => {
  window.location.href = "https://www.google.com";
});

/* ——— Fluid field ——— */
const canvas = document.querySelector<HTMLCanvasElement>("#fluid");
let fluid: FluidField | null = null;

if (canvas) {
  fluid = new FluidField({ canvas, reducedMotion });
  fluid.startLoop();
}

/* ——— Mobile nav ——— */
const toggle = document.querySelector<HTMLButtonElement>("#nav-toggle");
const nav = document.querySelector<HTMLElement>("#site-nav");

const closeNav = () => {
  nav?.classList.remove("is-open");
  toggle?.setAttribute("aria-expanded", "false");
};

toggle?.addEventListener("click", () => {
  const open = nav?.classList.toggle("is-open");
  toggle.setAttribute("aria-expanded", open ? "true" : "false");
});

nav?.querySelectorAll("a").forEach((a) => a.addEventListener("click", closeNav));

/* ——— Strain ribbon: drag + fluid accent ——— */
const ribbon = document.querySelector<HTMLElement>("#strain-ribbon");
const strains = Array.from(document.querySelectorAll<HTMLElement>(".strain"));

if (ribbon) {
  let dragging = false;
  let startX = 0;
  let scrollLeft = 0;

  ribbon.addEventListener("pointerdown", (e) => {
    dragging = true;
    startX = e.clientX;
    scrollLeft = ribbon.scrollLeft;
    ribbon.setPointerCapture(e.pointerId);
  });

  ribbon.addEventListener("pointermove", (e) => {
    if (!dragging) return;
    ribbon.scrollLeft = scrollLeft - (e.clientX - startX);
  });

  const endDrag = () => {
    dragging = false;
  };
  ribbon.addEventListener("pointerup", endDrag);
  ribbon.addEventListener("pointercancel", endDrag);

  const syncActive = () => {
    const mid = ribbon.scrollLeft + ribbon.clientWidth * 0.35;
    let best: HTMLElement | null = null;
    let bestDist = Infinity;
    for (const s of strains) {
      const center = s.offsetLeft + s.offsetWidth * 0.5;
      const d = Math.abs(center - mid);
      if (d < bestDist) {
        bestDist = d;
        best = s;
      }
    }
    strains.forEach((s) => s.classList.toggle("is-active", s === best));
    if (best && fluid) {
      const hue = Number(best.dataset.hue || 72);
      fluid.setAccentHue(hue);
    }
  };

  ribbon.addEventListener("scroll", () => syncActive(), { passive: true });
  syncActive();
}

/* ——— Drop form ——— */
const form = document.querySelector<HTMLFormElement>("#drop-form");
const note = document.querySelector<HTMLElement>("#drop-note");

form?.addEventListener("submit", (e) => {
  e.preventDefault();
  form.hidden = true;
  if (note) note.hidden = false;
});

/* ——— GSAP motion (2–3 intentional systems) ——— */
if (!reducedMotion) {
  // 1) Hero brand rise
  gsap.from(".brand-lockup", {
    y: 48,
    opacity: 0,
    duration: 1.15,
    ease: "power3.out",
    delay: 0.15,
  });
  gsap.from(".hero__headline, .hero__lede, .hero__cta", {
    y: 28,
    opacity: 0,
    duration: 0.9,
    ease: "power2.out",
    stagger: 0.12,
    delay: 0.35,
  });

  // 2) Section reveals tied to scroll
  gsap.utils.toArray<HTMLElement>("[data-section]").forEach((section) => {
    if (section.dataset.section === "hero") return;
    gsap.from(section.querySelectorAll(".section__index, h2, p, .btn, .melt__stage, .strain-ribbon, .drop-form"), {
      y: 36,
      opacity: 0,
      duration: 0.85,
      ease: "power2.out",
      stagger: 0.08,
      scrollTrigger: {
        trigger: section,
        start: "top 78%",
      },
    });
  });

  // 3) Melt orbs respond to pointer (soft parallax physics)
  const stage = document.querySelector<HTMLElement>("#melt-stage");
  if (stage) {
    const orbs = stage.querySelectorAll<HTMLElement>("[data-parallax]");
    stage.addEventListener(
      "pointermove",
      (e) => {
        const rect = stage.getBoundingClientRect();
        const nx = (e.clientX - rect.left) / rect.width - 0.5;
        const ny = (e.clientY - rect.top) / rect.height - 0.5;
        orbs.forEach((orb) => {
          const depth = Number(orb.dataset.parallax || 0.3);
          gsap.to(orb, {
            x: nx * 60 * depth,
            y: ny * 40 * depth,
            duration: 0.7,
            ease: "power3.out",
            overwrite: "auto",
          });
        });
      },
      { passive: true },
    );
  }
}

/* ——— Cleanup ——— */
window.addEventListener("pagehide", () => fluid?.stop());
