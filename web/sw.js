/* PNB offline service worker — versioned at WASM build time via Makefile.release.wasm. */
const CACHE_PREFIX = "pnb-offline-";
const CACHE_NAME = CACHE_PREFIX + "__PNB_BUILD_ID__";

const PRECACHE_URLS = [
    "./",
    "./index.html",
    "./landing.css",
    "./favicon.svg",
    "./manifest.json",
    "./screenshot.png",
    "./play/",
    "./play/index.html",
    "./play/build-__PNB_BUILD_ID__/index.js",
    "./play/build-__PNB_BUILD_ID__/index.wasm",
    "./play/build-__PNB_BUILD_ID__/index.data",
    "./play/build-__PNB_BUILD_ID__/virtual-pad.css",
    "./play/build-__PNB_BUILD_ID__/virtual-pad.js"
];

self.addEventListener("install", function (event) {
    event.waitUntil(
        caches.open(CACHE_NAME).then(function (cache) {
            return cache.addAll(PRECACHE_URLS);
        }).then(function () {
            return self.skipWaiting();
        })
    );
});

self.addEventListener("activate", function (event) {
    event.waitUntil(
        caches.keys().then(function (keys) {
            return Promise.all(
                keys.map(function (key) {
                    if (key.indexOf(CACHE_PREFIX) === 0 && key !== CACHE_NAME) {
                        return caches.delete(key);
                    }
                    return Promise.resolve();
                })
            );
        }).then(function () {
            return self.clients.claim();
        })
    );
});

self.addEventListener("fetch", function (event) {
    var req = event.request;
    if (req.method !== "GET") return;

    var url = new URL(req.url);
    if (url.origin !== self.location.origin) return;

    var isNav = req.mode === "navigate" ||
        (req.headers.get("accept") || "").indexOf("text/html") !== -1;

    if (isNav) {
        event.respondWith(
            fetch(req).then(function (resp) {
                if (resp && resp.ok) {
                    var copy = resp.clone();
                    caches.open(CACHE_NAME).then(function (cache) {
                        cache.put(req, copy);
                    });
                }
                return resp;
            }).catch(function () {
                return caches.match(req, { ignoreSearch: true }).then(function (hit) {
                    if (hit) return hit;
                    if (url.pathname.indexOf("/play") !== -1) {
                        return caches.match("./play/index.html");
                    }
                    return caches.match("./index.html");
                });
            })
        );
        return;
    }

    event.respondWith(
        caches.match(req, { ignoreSearch: true }).then(function (cached) {
            if (cached) return cached;
            return fetch(req).then(function (resp) {
                if (resp && resp.ok) {
                    var copy = resp.clone();
                    caches.open(CACHE_NAME).then(function (cache) {
                        cache.put(req, copy);
                    });
                }
                return resp;
            });
        })
    );
});
