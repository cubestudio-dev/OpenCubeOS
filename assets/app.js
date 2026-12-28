/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS website facade logic:
   - theme: light/dark, defaults to the system preference, manual choice
     persisted in localStorage ("oc-theme"), follows the system again
     only while the user has not overridden it
   - language: EN/ZH, defaults to the browser language, persisted in
     localStorage ("oc-lang"); re-applies every data-i18n /
     data-i18n-html node and re-fills SITE_DATA numbers afterwards
   - mobile nav (hamburger)
   - download page + stats filled from site-data.js (release script) */
(function () {
  "use strict";

  /* =================== theme =================== */
  var THEME_KEY = "oc-theme";
  var themeMedia = window.matchMedia
    ? window.matchMedia("(prefers-color-scheme: dark)") : null;

  function currentTheme() {
    return document.documentElement.getAttribute("data-theme") || "light";
  }
  function setTheme(t, persist) {
    document.documentElement.setAttribute("data-theme", t);
    if (persist) {
      try { localStorage.setItem(THEME_KEY, t); } catch (e) { /* private mode */ }
    }
    updateThemeButton();
  }
  function updateThemeButton() {
    var b = document.getElementById("theme-btn");
    if (!b) return;
    var dark = currentTheme() === "dark";
    b.textContent = dark ? "\u2600\uFE0F" : "\uD83C\uDF19";
    b.setAttribute("aria-label",
      window.OC_LANG === "zh"
        ? (dark ? "\u5207\u6362\u5230\u6D45\u8272\u4E3B\u9898" : "\u5207\u6362\u5230\u6DF1\u8272\u4E3B\u9898")
        : (dark ? "Switch to light theme" : "Switch to dark theme"));
  }
  /* the inline <head> snippet has already resolved the initial theme
     (system preference or the stored override) before CSS paints. */
  if (themeMedia && typeof themeMedia.addEventListener === "function") {
    themeMedia.addEventListener("change", function (ev) {
      /* follow the system ONLY while the user has not chosen manually */
      var stored = null;
      try { stored = localStorage.getItem(THEME_KEY); } catch (e) { /* noop */ }
      if (!stored) setTheme(ev.matches ? "dark" : "light", false);
    });
  }
  var themeBtn = document.getElementById("theme-btn");
  if (themeBtn) {
    themeBtn.addEventListener("click", function () {
      setTheme(currentTheme() === "dark" ? "light" : "dark", true);
    });
  }

  /* =================== language =================== */
  var LANG_KEY = "oc-lang";
  window.OC_LANG = "en";

  function detectLang() {
    /* explicit ?lang=zh|en wins (e.g. links from the zh docs center)
       and is persisted like a manual switch */
    try {
      var q = new URLSearchParams(window.location.search).get("lang");
      if (q === "en" || q === "zh") return q;
    } catch (e) { /* old browsers */ }
    try {
      var saved = localStorage.getItem(LANG_KEY);
      if (saved === "en" || saved === "zh") return saved;
    } catch (e) { /* private mode */ }
    var nav = (navigator.language || navigator.userLanguage || "en").toLowerCase();
    return nav.indexOf("zh") === 0 ? "zh" : "en";
  }

  /* WP-11b-fix3: a fact placeholder in a dictionary string or in the
     static page text - "{stats.commands}", "{stats.lines}" ... - is
     resolved from SITE_DATA.stats, so a number the facade quotes exists
     in exactly one place (site-data.js, written by the release script
     from the fact source).  An unknown key is left as written, never
     replaced by a guess - tools/audit/verify_website_facts.sh reports
     it.  (The deployed HTML already carries the digits: website's
     build.sh runs tools/site_resolve_stats.py over out/.) */
  function resolveStats(str) {
    var st = window.SITE_DATA && window.SITE_DATA.stats;
    if (!str || str.indexOf("{stats.") < 0 || !st) return str;
    return str.replace(/\{stats\.([A-Za-z0-9_]+)\}/g, function (m, k) {
      var v = st[k];
      return v === undefined ? m : String(v);
    });
  }

  /* the placeholders that sit in the page's own markup (text nodes, the
     meta description, the data-count an animation reads) */
  function resolveStaticStats() {
    var st = window.SITE_DATA && window.SITE_DATA.stats;
    if (!st) return;
    var walker = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT);
    var nodes = [];
    while (walker.nextNode()) {
      if (walker.currentNode.nodeValue.indexOf("{stats.") >= 0)
        nodes.push(walker.currentNode);
    }
    for (var i = 0; i < nodes.length; i++)
      nodes[i].nodeValue = resolveStats(nodes[i].nodeValue);
    var metas = document.querySelectorAll('meta[name="description"]');
    for (var m = 0; m < metas.length; m++) {
      var c = metas[m].getAttribute("content");
      if (c && c.indexOf("{stats.") >= 0)
        metas[m].setAttribute("content", resolveStats(c));
    }
    var attrs = document.querySelectorAll("[data-count]");
    for (var a = 0; a < attrs.length; a++) {
      var dc = attrs[a].getAttribute("data-count");
      if (dc && dc.indexOf("{stats.") >= 0)
        attrs[a].setAttribute("data-count", resolveStats(dc));
    }
  }

  /* Dictionary strings are written as HTML: they carry entities such as
     &nbsp; / &rarr; / &gt;.  A text node has to show the character, not the
     entity, so the string is decoded once before it goes into textContent,
     a placeholder or an alt text (WP-11b-fix3: the homepage showed
     "100&nbsp;Hz" literally).  textarea.innerHTML turns entities into plain
     text and executes nothing. */
  function asText(s) {
    if (s.indexOf("&") < 0) return s;
    var t = document.createElement("textarea");
    t.innerHTML = s;
    return t.value;
  }

  function applyLang(lang) {
    window.OC_LANG = lang;
    var dict = window.I18N && window.I18N[lang];
    if (!dict) return;
    try { localStorage.setItem(LANG_KEY, lang); } catch (e) { /* noop */ }

    document.documentElement.setAttribute("lang", lang === "zh" ? "zh-CN" : "en");

    /* text nodes */
    var nodes = document.querySelectorAll("[data-i18n]");
    for (var i = 0; i < nodes.length; i++) {
      var k = nodes[i].getAttribute("data-i18n");
      if (dict[k] !== undefined) nodes[i].textContent = asText(resolveStats(dict[k]));
    }
    /* html nodes (values may embed <span id=..> placeholders) */
    var htmls = document.querySelectorAll("[data-i18n-html]");
    for (var j = 0; j < htmls.length; j++) {
      var hk = htmls[j].getAttribute("data-i18n-html");
      if (dict[hk] !== undefined) htmls[j].innerHTML = resolveStats(dict[hk]);
    }
    /* placeholders / aria labels keyed with -ph / -al suffixes */
    var phs = document.querySelectorAll("[data-i18n-ph]");
    for (var p = 0; p < phs.length; p++) {
      var pk = phs[p].getAttribute("data-i18n-ph");
      if (dict[pk] !== undefined) phs[p].setAttribute("placeholder", asText(resolveStats(dict[pk])));
    }
    /* image alt texts (accessibility, follows the language) */
    var alts = document.querySelectorAll("[data-i18n-alt]");
    for (var al = 0; al < alts.length; al++) {
      var ak = alts[al].getAttribute("data-i18n-alt");
      if (dict[ak] !== undefined) alts[al].setAttribute("alt", asText(resolveStats(dict[ak])));
    }

    /* page title */
    var tt = document.querySelector("title");
    if (tt) {
      var tk = tt.getAttribute("data-i18n");
      if (tk && dict[tk] !== undefined) tt.textContent = asText(resolveStats(dict[tk]));
    }

    /* language segment buttons */
    var segs = document.querySelectorAll(".seg button[data-lang]");
    for (var s = 0; s < segs.length; s++) {
      var on = segs[s].getAttribute("data-lang") === lang;
      segs[s].classList.toggle("active", on);
      segs[s].setAttribute("aria-pressed", on ? "true" : "false");
    }

    /* mobile nav toggle aria label */
    var nt = document.getElementById("nav-toggle");
    if (nt && dict["nav.menu"] !== undefined) {
      nt.setAttribute("aria-label", dict["nav.menu"]);
    }

    /* links into the docs center follow the language:
       EN -> docs/..., ZH -> docs/zh/... (idempotent, reversible).
       Runs AFTER the data-i18n-html replacement so dictionary-embedded
       hrefs are normalized too. */
    var docLinks = document.querySelectorAll('a[href^="docs/"]');
    for (var d = 0; d < docLinks.length; d++) {
      var href = docLinks[d].getAttribute("href");
      if (lang === "zh" && href.indexOf("docs/zh/") !== 0) {
        docLinks[d].setAttribute("href", "docs/zh/" + href.slice(5));
      } else if (lang === "en" && href.indexOf("docs/zh/") === 0) {
        docLinks[d].setAttribute("href", href.slice(8));
      }
    }

    updateThemeButton();
    /* dynamic parts of the download page are language-dependent */
    fillSiteData();
  }

  var segButtons = document.querySelectorAll(".seg button[data-lang]");
  for (var sb = 0; sb < segButtons.length; sb++) {
    segButtons[sb].addEventListener("click", function () {
      applyLang(this.getAttribute("data-lang"));
    });
  }

  /* =================== mobile nav =================== */
  var navToggle = document.getElementById("nav-toggle");
  if (navToggle) {
    navToggle.addEventListener("click", function () {
      var open = document.body.classList.toggle("nav-open");
      navToggle.setAttribute("aria-expanded", open ? "true" : "false");
    });
    /* close when a link is picked */
    var links = document.querySelectorAll(".nav-links a");
    for (var l = 0; l < links.length; l++) {
      links[l].addEventListener("click", function () {
        document.body.classList.remove("nav-open");
        navToggle.setAttribute("aria-expanded", "false");
      });
    }
  }

  /* =================== release data =================== */
  function $(id) { return document.getElementById(id); }
  function text(id, v) { var e = $(id); if (e) e.textContent = v; }
  function href(id, v) { var e = $(id); if (e) e.href = v; }
  function fmt(n) {
    return n.toLocaleString ? n.toLocaleString("en-US") : String(n);
  }

  function fillSiteData() {
    var d = window.SITE_DATA;
    if (!d) return;

    /* facade stats (ids may live inside data-i18n-html values) */
    text("stat-cmds", d.stats.commands);
    text("stat-cmds2", d.stats.commands);
    text("stat-ifaces", d.stats.interfaces);
    text("stat-syscalls", d.stats.syscalls);
    text("stat-lines", d.stats.lines);
    text("stat-lines2", d.stats.lines);
    /* the per-service op counts of the architecture page's L1SVC table
       (WP-11b-fix3: the cells carry data-svc="<folder>"; the figures
       come from the L1SVC ABI header via interfaces.json) */
    var svc = {};
    if (d.l1svc) for (var li = 0; li < d.l1svc.length; li++) svc[d.l1svc[li][0]] = d.l1svc[li][1];
    var cells = document.querySelectorAll("td[data-svc]");
    for (var ci = 0; ci < cells.length; ci++) {
      var f = cells[ci].getAttribute("data-svc");
      if (svc[f] !== undefined) cells[ci].textContent = String(svc[f]);
    }
    resolveStaticStats();
    var fb = $("foot-build");
    if (fb) fb.textContent = (window.OC_LANG === "zh" ? "\u6784\u5EFA " : "build ") + d.build;
    var qv = document.querySelectorAll(".qsver, #qs-ver");
    for (var i = 0; i < qv.length; i++) qv[i].textContent = d.version;

    /* Any element marked .oc-ver shows the current version. The pages used
       to hardcode the milestone name in a dozen places (title, hero,
       terminal animation, screenshot captions, download filenames), so
       every release left the site advertising the previous one. Marking
       them and filling from site-data.js means a release cannot drift from
       what the pages say. */
    var ov = document.querySelectorAll(".oc-ver");
    for (var i = 0; i < ov.length; i++) ov[i].textContent = d.version;
    /* .oc-filever is the version as it appears inside an asset filename. */
    var fv = document.querySelectorAll(".oc-filever");
    for (var i = 0; i < fv.length; i++) fv[i].textContent = d.version;
    /* The document title and the release link follow the same source. */
    if (document.title.indexOf("Open Cube OS") === 0) {
      document.title = "Open Cube OS " + d.version +
        " - a from-scratch x86_64 kernel that boots into ring 3";
    }
    var rl = $("dl-release-link");
    if (rl) {
      var relBase = (d.links && d.links.releases) ||
        "https://github.com/cubestudio-dev/OpenCubeOS/releases";
      rl.setAttribute("href", relBase + "/tag/v" + d.version);
    }

    /* download page */
    if ($("dl-version")) {
      /* P2D3C (spec 4.9): the defensive fallback for every download
         button - a missing asset must land on the GitHub Releases page,
         never on a dead '#' link. */
      var GH_RELEASES =
        "https://github.com/cubestudio-dev/OpenCubeOS/releases";
      text("dl-version", d.version);
      text("dl-build", d.build);
      text("dl-date", d.date);

      var a = d.assets;
      var rows = [["iso", "iso"], ["src", "src"], ["ota", "ota"]];
      for (var r = 0; r < rows.length; r++) {
        var k = rows[r][0];
        var ast = a[k];
        if (!ast) continue;
        text(k + "-name", ast.name);
        var sizeEl = $(k + "-size");
        if (sizeEl) {
          sizeEl.textContent = ast.size_h + " (" + fmt(ast.size) +
            (window.OC_LANG === "zh" ? " \u5B57\u8282)" : " bytes)");
        }
        text(k + "-sha", "SHA256: " + ast.sha256);
        href(k + "-url", ast.url);
      }

      /* WP06e/P2D3C: the development-preview pair (SITE_DATA.dev -
         GENERATED by tools/update_website.sh from dist/). When the dev
         block or one of its assets is missing the button falls back to
         the GitHub Releases page instead of keeping the dead '#' href
         (spec 4.9 defensive hardening). */
      /* WP-compat B8: the dev channel is the FOUR-asset surface (ISO +
         OCSE + OTA + src) the workpack spec demands. */
      var drows = [["oc", "opencube"], ["ocse", "ocse"],
                   ["ota", "ota"], ["src", "src"]];
      for (var r2 = 0; r2 < drows.length; r2++) {
        var kk = drows[r2][0];
        var dst = (d.dev && d.dev.assets)
          ? d.dev.assets[drows[r2][1]] : null;
        if (!dst) {
          href("dev-" + kk + "-url", GH_RELEASES);
          continue;
        }
        text("dev-" + kk + "-name", dst.name);
        var dSizeEl = $("dev-" + kk + "-size");
        if (dSizeEl) {
          dSizeEl.textContent = dst.size_h + " (" + fmt(dst.size) +
            (window.OC_LANG === "zh" ? " \u5B57\u8282)" : " bytes)");
        }
        text("dev-" + kk + "-sha", "SHA256: " + dst.sha256);
        href("dev-" + kk + "-url", dst.url);
      }

      /* history table: current release row + the history array. WP06e:
         an entry may carry its own iso_url (milestones whose asset is
         not opencube-<version>.iso, e.g. the OCIRE ISO). */
      var body = $("hist-body");
      if (body) {
        var html = "";
        if (a.iso) {
          html += "<tr><td class='v'>" + d.version + "</td><td>" + d.date +
                  "</td><td>" + (window.OC_LANG === "zh" ? "\u5F53\u524D" : "current") +
                  "</td><td>" + fmt(a.iso.size) +
                  "</td><td class='sha'>" + a.iso.sha256 + "</td></tr>";
        }
        if (d.dev && d.dev.version) {
          var dv = d.dev.assets && d.dev.assets.opencube;
          html += "<tr><td class='v'>" + d.dev.version + "</td><td>" +
                  d.dev.date + "</td><td><a href='" +
                  (dv ? dv.url : GH_RELEASES) + "'>iso</a></td><td>" +
                  (dv ? fmt(dv.size) : "-") +
                  "</td><td class='sha'>" + (dv ? dv.sha256 : "-") +
                  "</td></tr>";
        }
        for (var h = 0; h < (d.history || []).length; h++) {
          var e = d.history[h];
          /* WP-11b-fix5 (KI-WP11B-52): a row links its ISO only where this
             site really serves it (the history download area, named by
             the row's iso_url). Rows without one used to link
             downloads/opencube-<version>.iso, which answers 404 for every
             release but the current one - now an explicit non-link. */
          var isoRef = e.iso_url
            ? "<a href='" + e.iso_url + "'>iso</a>"
            : "<span class='nolink' title='" +
              (window.OC_LANG === "zh" ? "\u8BE5\u7248\u672C\u7684 ISO \u4E0D\u5728\u672C\u7AD9"
                                        : "the ISO of this release is not on this site") +
              "'>iso (" + (window.OC_LANG === "zh" ? "\u7AD9\u5185\u65E0" : "not on site") + ")</span>";
          html += "<tr><td class='v'>" + e.version + "</td><td>" + e.date +
                  "</td><td>" + isoRef + "</td><td>" + fmt(e.iso_size) +
                  "</td><td class='sha'>" + e.iso_sha + "</td></tr>";
        }
        body.innerHTML = html;
      }
    }

    /* sha click-to-copy (progressive enhancement) */
    var shas = document.querySelectorAll(".sha");
    for (var s2 = 0; s2 < shas.length; s2++) {
      (function (el) {
        if (el.dataset.copyBound) return;
        el.dataset.copyBound = "1";
        var t = function () {
          return window.I18N && window.I18N[window.OC_LANG] || {};
        };
        el.title = t()["sha.copy"] || "Click to copy";
        el.style.cursor = "pointer";
        el.addEventListener("click", function () {
          var txt = el.textContent.replace(/^SHA256:\s*/, "").trim();
          if (navigator.clipboard && navigator.clipboard.writeText) {
            navigator.clipboard.writeText(txt).then(function () {
              var old = el.title;
              el.title = t()["sha.copied"] || "Copied!";
              setTimeout(function () { el.title = old; }, 1200);
            });
          }
        });
      })(shas[s2]);
    }
  }

  /* =================== download channel tabs (WP06e) =================== */
  var tabDev = document.getElementById("tab-dev");
  var tabStable = document.getElementById("tab-stable");
  var panelDev = document.getElementById("panel-dev");
  var panelStable = document.getElementById("panel-stable");
  function setChannel(which) {
    var dev = which !== "stable";
    if (tabDev) {
      tabDev.classList.toggle("active", dev);
      tabDev.setAttribute("aria-pressed", dev ? "true" : "false");
    }
    if (tabStable) {
      tabStable.classList.toggle("active", !dev);
      tabStable.setAttribute("aria-pressed", !dev ? "true" : "false");
    }
    if (panelDev) panelDev.hidden = !dev;
    if (panelStable) panelStable.hidden = dev;
    try { localStorage.setItem("oc-dl-channel", dev ? "dev" : "stable"); }
    catch (e) { /* private mode */ }
  }
  if (tabDev && tabStable) {
    tabDev.addEventListener("click", function () { setChannel("dev"); });
    tabStable.addEventListener("click", function () { setChannel("stable"); });
    var storedChannel = null;
    try { storedChannel = localStorage.getItem("oc-dl-channel"); }
    catch (e) { /* private mode */ }
    if (storedChannel === "stable") setChannel("stable");
  }

  /* =================== 2.0.0 motion layer ===================
     - terminal card: line-by-line staggered reveal
     - stats strip: count-up when scrolled into view
     - sections/feat cards: scroll-reveal (respects prefers-reduced-
       motion: everything appears instantly, nothing moves)
     =========================================================== */
  function reducedMotion() {
    return window.matchMedia &&
      window.matchMedia("(prefers-reduced-motion: reduce)").matches;
  }

  function animateTerminal() {
    var pre = document.getElementById("hero-term");
    if (!pre) return;
    var lines = pre.innerHTML.split("\n");
    var stagger = reducedMotion() ? 0 : 170;
    pre.innerHTML = lines.map(function (ln, i) {
      return '<span class="tl" style="animation-delay:' +
        (i * stagger) + 'ms">' + (ln || " ") + "</span>";
    }).join("\n");
    /* the blinking caret rides on the last line */
    var last = pre.querySelector(".tl:last-child");
    if (last && !reducedMotion()) last.classList.add("caret-line");
  }

  function countUp(el) {
    var target = parseInt(el.getAttribute("data-count"), 10);
    if (!isFinite(target)) { return; }
    if (reducedMotion()) { el.textContent = String(target); return; }
    var dur = 1100, t0 = null;
    function step(ts) {
      if (!t0) t0 = ts;
      var p = Math.min(1, (ts - t0) / dur);
      /* ease-out cubic */
      var e = 1 - Math.pow(1 - p, 3);
      el.textContent = fmt(Math.round(target * e));
      if (p < 1) requestAnimationFrame(step);
      else el.textContent = fmt(target);
    }
    requestAnimationFrame(step);
  }

  function setupReveal() {
    var targets = document.querySelectorAll(
      ".section, .stats-strip, .feat, .step, .term-card, .terminal-card");
    if (reducedMotion() || !("IntersectionObserver" in window)) {
      for (var i = 0; i < targets.length; i++)
        targets[i].classList.add("in");
      return;
    }
    var io = new IntersectionObserver(function (entries) {
      entries.forEach(function (en) {
        if (en.isIntersecting) {
          en.target.classList.add("in");
          var n = en.target.querySelector &&
            en.target.querySelector(".n[data-count]");
          if (n) countUp(n);
          io.unobserve(en.target);
        }
      });
    }, { threshold: 0.15 });
    for (var j = 0; j < targets.length; j++) {
      targets[j].classList.add("reveal");
      io.observe(targets[j]);
    }
    /* count-up also for hero-adjacent stats already in view */
    var first = document.querySelector(".stats-strip .n[data-count]");
    if (first) countUp(first);
  }

  /* =================== boot =================== */
  applyLang(detectLang());
  /* fillSiteData() is called by applyLang(); keep an explicit call for
     the case where I18N failed to load (dictionary script blocked) */
  fillSiteData();
  animateTerminal();
  setupReveal();
})();
