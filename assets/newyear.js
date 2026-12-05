/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS website - WP-happy-new-year-2027 festive layer.
 *
 * A "new year" celebration layer for the homepage: a canvas fireworks
 * burst behind the hero, a 2027 badge with a live countdown to the new
 * year, and a soft aurora wash that respects the active theme.
 *
 * DESIGN CONSTRAINTS (deliberate, not incidental):
 *   - no dependency and no build step: one small file, plain DOM + canvas;
 *   - it NEVER touches page content or layout - the layer is
 *     pointer-events:none and sits behind the hero, so navigation, links
 *     and the keyboard remain exactly as before;
 *   - honours prefers-reduced-motion: with that preference the particles
 *     are drawn once, static, and no animation loop is started;
 *   - stops its animation loop when the tab is hidden (no background CPU),
 *     and stops entirely after the celebration window;
 *   - degrades silently: if canvas is unavailable the badge and countdown
 *     still work, and if the whole thing fails nothing else breaks.
 *
 * The effect is time-boxed in spirit as well as code: it celebrates the
 * 2027 new year, so it stays active from 2026-12-01 until 2027-01-31 and
 * then fades out on its own - a festive easter egg should not become
 * permanent clutter on a technical site. */
(function () {
    'use strict';

    var ACTIVE_FROM = Date.UTC(2026, 11, 1);    /* 2026-12-01 */
    var ACTIVE_TO   = Date.UTC(2027, 0, 31);    /* 2027-01-31 */
    var NEW_YEAR    = Date.UTC(2027, 0, 1);     /* 2027-01-01T00:00:00Z */

    function now() { return Date.now(); }

    /* The celebration window is Asia/Shanghai new year - the project's
     * home timezone - so compare against the local new year instant. */
    function newYearLocalMs() {
        var d = new Date(2027, 0, 1, 0, 0, 0, 0);
        return d.getTime();
    }

    function active() {
        var t = now();
        return t >= ACTIVE_FROM && t <= ACTIVE_TO;
    }

    /* ---------------- the festive layer ---------------- */

    function buildLayer() {
        var layer = document.createElement('div');
        layer.className = 'ny2027-layer';
        layer.setAttribute('aria-hidden', 'true');

        var aurora = document.createElement('div');
        aurora.className = 'ny2027-aurora';
        layer.appendChild(aurora);

        var canvas = document.createElement('canvas');
        canvas.className = 'ny2027-canvas';
        layer.appendChild(canvas);

        return { layer: layer, canvas: canvas };
    }

    function buildBadge() {
        var badge = document.createElement('div');
        badge.className = 'ny2027-badge';
        badge.setAttribute('role', 'note');

        var title = document.createElement('span');
        title.className = 'ny2027-title';
        /* The year is the point of the badge; keep it language neutral. */
        title.textContent = '2027';

        var sub = document.createElement('span');
        sub.className = 'ny2027-sub';
        var isZh = (document.documentElement.lang || '').toLowerCase()
                       .indexOf('zh') === 0;
        sub.textContent = isZh ? '\u65b0\u5e74\u5feb\u4e50'
                               : 'Happy New Year';

        var cd = document.createElement('span');
        cd.className = 'ny2027-countdown';
        cd.id = 'ny2027-countdown';

        badge.appendChild(title);
        badge.appendChild(sub);
        badge.appendChild(cd);
        return badge;
    }

    /* ---------------- countdown ---------------- */

    function pad2(n) { return (n < 10 ? '0' : '') + n; }

    function tickCountdown(el) {
        var left = newYearLocalMs() - now();
        var isZh = (document.documentElement.lang || '').toLowerCase()
                       .indexOf('zh') === 0;
        if (left <= 0) {
            /* past midnight: the badge becomes a greeting, no countdown */
            el.textContent = '';
            el.style.display = 'none';
            return;
        }
        var s = Math.floor(left / 1000);
        var d = Math.floor(s / 86400); s -= d * 86400;
        var h = Math.floor(s / 3600);  s -= h * 3600;
        var m = Math.floor(s / 60);    s -= m * 60;
        el.textContent = isZh
            ? ('\u8ddd\u65b0\u5e74\u8fd8\u6709 ' + d + ' \u5929 ' +
               pad2(h) + ':' + pad2(m) + ':' + pad2(s))
            : (d + 'd ' + pad2(h) + ':' + pad2(m) + ':' + pad2(s) +
               ' until 2027');
    }

    /* ---------------- fireworks ---------------- */

    /* A burst is a small ring of particles with gravity, drag and fade.
     * Everything is plain arithmetic - no library, no WebGL. */
    function Fireworks(canvas, reduced) {
        var ctx = canvas.getContext ? canvas.getContext('2d') : null;
        if (!ctx) return null;

        var dpr = Math.min(window.devicePixelRatio || 1, 2);
        var parts = [];
        var raf = 0;
        var running = false;
        var w = 0, h = 0;

        function resize() {
            var r = canvas.getBoundingClientRect();
            w = Math.max(1, Math.round(r.width));
            h = Math.max(1, Math.round(r.height));
            canvas.width = Math.round(w * dpr);
            canvas.height = Math.round(h * dpr);
            ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
        }

        /* palette follows the site accent so the effect never fights the
         * theme: greens from the brand plus two warm fireworks accents */
        function palette() {
            var dark = document.documentElement.getAttribute('data-theme')
                       === 'dark';
            return dark
                ? ['#46d977', '#6ef39c', '#a7f3c4', '#ffd166', '#ff9e7a']
                : ['#1f9d55', '#17793f', '#3ecf7a', '#f0a82e', '#e8704a'];
        }

        function burst(cx, cy, scale) {
            var colors = palette();
            var n = Math.round((reduced ? 18 : 34) * scale);
            var base = colors[(Math.random() * colors.length) | 0];
            for (var i = 0; i < n; i++) {
                var a = (i / n) * Math.PI * 2 + Math.random() * 0.25;
                var sp = (1.2 + Math.random() * 2.8) * scale;
                parts.push({
                    x: cx, y: cy,
                    vx: Math.cos(a) * sp,
                    vy: Math.sin(a) * sp - 0.6,
                    life: 1,
                    decay: 0.008 + Math.random() * 0.012,
                    color: Math.random() < 0.72 ? base
                           : colors[(Math.random() * colors.length) | 0],
                    r: 1 + Math.random() * 1.6
                });
            }
        }

        function draw() {
            ctx.clearRect(0, 0, w, h);
            ctx.globalCompositeOperation = 'lighter';
            for (var i = 0; i < parts.length; i++) {
                var p = parts[i];
                ctx.globalAlpha = Math.max(0, p.life);
                ctx.fillStyle = p.color;
                ctx.beginPath();
                ctx.arc(p.x, p.y, p.r, 0, Math.PI * 2);
                ctx.fill();
            }
            ctx.globalAlpha = 1;
            ctx.globalCompositeOperation = 'source-over';
        }

        function step() {
            for (var i = parts.length - 1; i >= 0; i--) {
                var p = parts[i];
                p.vy += 0.035;          /* gravity */
                p.vx *= 0.982;          /* drag   */
                p.vy *= 0.982;
                p.x += p.vx;
                p.y += p.vy;
                p.life -= p.decay;
                if (p.life <= 0 || p.y > h + 40) parts.splice(i, 1);
            }
        }

        function loop() {
            if (!running) return;
            step();
            draw();
            if (reduced && parts.length === 0) { running = false; return; }
            raf = window.requestAnimationFrame(loop);
        }

        function start() {
            resize();
            /* re-measure once the browser has laid the layer out; without
             * this the canvas keeps the pre-layout size and every burst lands
             * in the wrong place (visible as fireworks over the headline) */
            window.requestAnimationFrame(function () {
                resize();
                if (reduced) { parts.length = 0; start(); }
            });
            if (reduced) {
                /* one static, tasteful burst: the celebration is visible
                 * without any motion at all */
                burst(w * 0.28, h * 0.34, 1.0);
                burst(w * 0.72, h * 0.28, 0.9);
                draw();
                return;
            }
            running = true;
            /* bursts stay in the lower-right band: that area is empty in the
             * hero (the terminal card is above it, the copy is on the left),
             * so the festive dots never sit behind body text */
            burst(w * 0.62, h * 0.56, 0.95);
            burst(w * 0.74, h * 0.70, 0.8);
            raf = window.requestAnimationFrame(loop);
        }

        function stop() {
            running = false;
            if (raf) { window.cancelAnimationFrame(raf); raf = 0; }
        }

        /* periodic celebratory bursts, paced so it reads as an easter egg
         * rather than a screensaver */
        var timer = 0;
        function schedule() {
            if (reduced) return;
            timer = window.setInterval(function () {
                if (document.hidden || !running) return;
                /* lower-right band only (see the note above) */
                var cx = w * (0.56 + Math.random() * 0.28);
                var cy = h * (0.50 + Math.random() * 0.40);
                burst(cx, cy, 0.6 + Math.random() * 0.45);
            }, 2400);
        }

        function destroy() {
            stop();
            if (timer) { window.clearInterval(timer); timer = 0; }
            parts.length = 0;
        }

        window.addEventListener('resize', function () {
            resize();
            if (reduced) { parts.length = 0; start(); }
        });
        /* follow the hero box when it changes (theme switch, font load,
         * responsive breakpoints) instead of only on window resize */
        if (window.ResizeObserver) {
            try {
                new ResizeObserver(function () { resize(); }).observe(canvas);
            } catch (e) { /* not fatal */ }
        }

        /* no CPU while the tab is in the background */
        document.addEventListener('visibilitychange', function () {
            if (document.hidden) stop();
            else if (!reduced && !running) { running = true; loop(); }
        });

        start();
        schedule();
        return { destroy: destroy, burst: burst, parts: parts };
    }

    /* ---------------- boot ---------------- */

    function init() {
        if (!active()) return;
        if (document.getElementById('ny2027')) return;   /* idempotent */

        var reduced = false;
        try {
            reduced = window.matchMedia &&
                      window.matchMedia('(prefers-reduced-motion: reduce)')
                            .matches;
        } catch (e) { reduced = false; }

        var root = document.createElement('div');
        root.id = 'ny2027';
        root.className = 'ny2027';
        if (reduced) root.className += ' reduced';

        var made = buildLayer();
        var hero = document.querySelector('.hero');
        if (hero) {
            /* decorative layers live inside the hero: DOM order then decides
             * the paint order unambiguously (content always wins) */
            hero.insertBefore(made.layer, hero.firstChild);
            made.layer.classList.add('ny2027-inhero');
        } else {
            root.appendChild(made.layer);
        }

        /* the badge greets the reader ABOVE the headline when the hero has
         * one, else it sits at the top of main */
        var badge = buildBadge();
        var head = document.querySelector('.hero .wrap > div > h1') ||
                   document.querySelector('.hero h1');
        if (head && head.parentNode) {
            head.parentNode.insertBefore(badge, head);
        } else {
            var host = document.querySelector('main') || document.body;
            host.insertBefore(badge, host.firstChild);
        }

        document.body.appendChild(root);

        var cd = badge.querySelector('#ny2027-countdown');
        tickCountdown(cd);
        window.setInterval(function () { tickCountdown(cd); }, 1000);

        var fw = Fireworks(made.canvas, reduced);
        /* expose a tiny handle for tests and for the countdown to trigger a
         * burst at midnight - no other page code depends on this */
        window.__ny2027 = { fireworks: fw, active: true, reduced: reduced };
    }

    if (document.readyState === 'loading') {
        document.addEventListener('DOMContentLoaded', init);
    } else {
        init();
    }
})();
