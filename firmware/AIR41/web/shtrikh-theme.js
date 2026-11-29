"use strict";

(() => {
  const key = "shtrikh.theme";
  const themes = { light: "#20231f", dark: "#111416" };
  const root = document.documentElement;

  function readPreference() {
    try {
      return localStorage.getItem(key) === "dark" ? "dark" : "light";
    } catch {
      return "light";
    }
  }

  function applyTheme(theme) {
    root.dataset.theme = theme;
    const meta = document.querySelector('meta[name="theme-color"]');
    if (meta) meta.content = themes[theme];
    for (const button of document.querySelectorAll("[data-theme-toggle]")) {
      button.setAttribute("aria-checked", String(theme === "dark"));
    }
  }

  applyTheme(readPreference());
  document.addEventListener("DOMContentLoaded", () => {
    applyTheme(root.dataset.theme);
    for (const button of document.querySelectorAll("[data-theme-toggle]")) {
      button.addEventListener("click", () => {
        const theme = root.dataset.theme === "dark" ? "light" : "dark";
        applyTheme(theme);
        try {
          localStorage.setItem(key, theme);
        } catch {}
      });
    }
  });
  window.addEventListener("storage", (event) => {
    if (event.key === key) applyTheme(event.newValue === "dark" ? "dark" : "light");
  });
})();
