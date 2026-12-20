/*
 * Unified multi-touch virtual gamepad controller — shared by PNB and Sartre.
 *
 * Features:
 *   - Clean CSS Grid layout (zero canvas overlap in BOTH portrait and landscape)
 *   - Per-pointer multi-touch state tracking (e.g. hold A + direction to throw, release A)
 *   - Continuous slide-across D-pad (mode: 'dpad') with dynamic 4-way cardinal vs 8-way diagonal
 *     snapping, or horizontal slide rocker (mode: 'lr')
 *   - Automatic touch-primary detection + live hot-switching with physical keyboards
 *   - Stuck-key immunity on blur / visibilitychange / orientationchange
 *   - Zero external dependencies
 */
(function (global) {
    "use strict";

    // Leaving the page ends the running game, so it reads as closing, not as an in-game step back.
    var SVG_CLOSE =
        '<svg width="15" height="15" viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">' +
        '<path d="M3.5 3.5l9 9M12.5 3.5l-9 9"/></svg>';
    var SVG_FULLSCREEN =
        '<svg width="15" height="15" viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">' +
        '<path d="M2 6V2h4M14 6V2h-4M2 10v4h4M14 10v4h-4"/></svg>';
    var SVG_FULLSCREEN_EXIT =
        '<svg width="15" height="15" viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">' +
        '<path d="M6 2v4H2M10 2v4h4M6 14v-4H2M10 14v-4h4"/></svg>';
    var SVG_GAMEPAD =
        '<svg width="15" height="15" viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">' +
        '<rect x="1.5" y="4" width="13" height="8" rx="3"/><path d="M5 6.5v3M3.5 8h3"/><circle cx="10.8" cy="7.2" r="0.6" fill="currentColor"/><circle cx="12.2" cy="8.8" r="0.6" fill="currentColor"/></svg>';

    function isTouchPrimaryDevice() {
        try {
            var params = new URLSearchParams(window.location.search);
            var forced = params.get("touch");
            if (forced === "1" || forced === "true") return true;
            if (forced === "0" || forced === "false") return false;
        } catch (e) {}

        if (navigator.userAgentData && typeof navigator.userAgentData.mobile === "boolean") {
            if (navigator.userAgentData.mobile) return true;
        }
        var ua = (navigator.userAgent || "").toLowerCase();
        if (/android|iphone|ipad|ipod|windows phone|webos|blackberry|opera mini/.test(ua)) {
            return true;
        }
        if (window.matchMedia) {
            var coarse = window.matchMedia("(pointer: coarse)").matches;
            var anyFine = window.matchMedia("(any-pointer: fine)").matches;
            if (coarse && !anyFine) return true;
        }
        return false;
    }

    function isTouchCapableDevice() {
        if (isTouchPrimaryDevice()) return true;
        if ("ontouchstart" in window || (navigator.maxTouchPoints && navigator.maxTouchPoints > 0)) {
            return true;
        }
        if (window.matchMedia && window.matchMedia("(any-pointer: coarse)").matches) {
            return true;
        }
        return false;
    }

    function getForcedTouchParam() {
        try {
            var params = new URLSearchParams(window.location.search);
            var forced = params.get("touch");
            if (forced === "1" || forced === "true") return true;
            if (forced === "0" || forced === "false") return false;
        } catch (e) {}
        return null;
    }

    function createVirtualPad(config) {
        var stage = config.stage || document.querySelector(".vp-stage");
        var onAction = config.onAction || function () {};
        var onModeChange = config.onModeChange || function () {};
        var onResizeHint = config.onResizeHint || function () {};
        var leftMode = config.leftMode || "dpad"; // 'dpad' | 'lr'
        var auxButtons = config.auxButtons || []; // [{ action, badge, ariaLabel }]
        var primaryButton = config.primaryButton || { action: "ACTION", badge: "A", label: "" };
        var secondaryButton = config.secondaryButton || null;
        var pauseAction = config.pauseAction || null; // { action, label }
        var backHref = config.backHref || null;
        // A game that loads after the page can start the nudge itself, through armFullscreenNudge().
        var nudgeArmed = !config.deferFullscreenNudge;

        var active = false;
        var cardinalOnly = true;
        var cardinalWhileActionHeld = !!config.cardinalWhileActionHeld;
        var forcedParam = getForcedTouchParam();
        var forcedTouch = forcedParam === true;
        var forcedOff = forcedParam === false;

        // Reference-counted held actions across all simultaneous pointers
        var actionCounts = Object.create(null);
        var pointers = new Map(); // pointerId -> the control and actions it holds

        function setPointerActions(pointerId, control, nextList) {
            var pointer = pointers.get(pointerId);
            var prev = pointer ? pointer.actions : null;
            var next = new Set(nextList);

            if (prev) {
                prev.forEach(function (act) {
                    if (!next.has(act)) decrementAction(act);
                });
            }
            next.forEach(function (act) {
                if (!prev || !prev.has(act)) incrementAction(act);
            });

            pointers.set(pointerId, { control: control, actions: next });
        }

        function endPointer(pointerId, cancelled) {
            var pointer = pointers.get(pointerId);
            if (!pointer) return;
            pointers.delete(pointerId);
            if (dpadPointerId === pointerId) {
                dpadPointerId = null;
                lastDpadEvent = null;
            }
            pointer.actions.forEach(function (act) { decrementAction(act, cancelled); });
        }

        function releaseControls(root) {
            pointers.forEach(function (pointer, id) {
                if (root.contains(pointer.control)) endPointer(id, true);
            });
        }

        function incrementAction(act) {
            var n = (actionCounts[act] || 0) + 1;
            actionCounts[act] = n;
            if (n === 1) {
                onAction(act, true);
                updateVisualPressed(act, true);
            }
        }

        function decrementAction(act, cancelled) {
            var n = (actionCounts[act] || 0) - 1;
            if (n <= 0) {
                delete actionCounts[act];
                onAction(act, false, cancelled);
                updateVisualPressed(act, false);
            } else {
                actionCounts[act] = n;
            }
        }

        function isActionHeld(act) {
            return (actionCounts[act] || 0) > 0;
        }

        function releaseAll() {
            pointers.forEach(function (pointer, id) {
                endPointer(id, true);
            });
        }

        var actionElements = Object.create(null);
        function registerActionEl(act, el) {
            if (!actionElements[act]) actionElements[act] = [];
            actionElements[act].push(el);
        }

        function updateVisualPressed(act, down) {
            var list = actionElements[act];
            if (!list) return;
            for (var i = 0; i < list.length; i++) {
                list[i].classList.toggle("pressed", !!down);
            }
        }

        // --- Utility corners (flow into 1 slim row in portrait, top of side rails in landscape) ---
        var utilLeft = document.createElement("div");
        utilLeft.className = "vp-util-left";

        if (backHref) {
            var backLink = document.createElement("a");
            backLink.className = "vp-util-btn";
            backLink.href = backHref;
            backLink.innerHTML = SVG_CLOSE;
            backLink.setAttribute("aria-label", "Close");
            bindPressFeedback(backLink);
            utilLeft.appendChild(backLink);
        }

        var fsBtn = document.createElement("button");
        fsBtn.type = "button";
        fsBtn.className = "vp-util-btn";
        bindPressFeedback(fsBtn);
        fsBtn.addEventListener("click", function () {
            // A refusal leaves the page as it was; the button keeps showing the state it is in.
            var request = null;
            try {
                if (!document.fullscreenElement) {
                    var root = document.documentElement;
                    if (root.requestFullscreen) request = root.requestFullscreen();
                } else if (document.exitFullscreen) {
                    request = document.exitFullscreen();
                }
            } catch (e) {}
            if (request && typeof request.catch === "function") request.catch(function () {});
        });
        if (!document.documentElement.requestFullscreen) {
            fsBtn.classList.add("vp-hidden");
        }
        // Outside fullscreen, once armed, the button carries vp-nudge, which the stylesheet pulses.
        function syncFullscreenButton() {
            var on = !!document.fullscreenElement;
            fsBtn.innerHTML = on ? SVG_FULLSCREEN_EXIT : SVG_FULLSCREEN;
            fsBtn.setAttribute("aria-label", on ? "Exit fullscreen" : "Fullscreen");
            fsBtn.classList.toggle("vp-nudge", nudgeArmed && !on);
            fsBtn.classList.remove("pressed");
        }
        document.addEventListener("fullscreenchange", syncFullscreenButton);
        syncFullscreenButton();
        utilLeft.appendChild(fsBtn);

        var utilRight = document.createElement("div");
        utilRight.className = "vp-util-right";

        var pauseBtn = null;
        if (pauseAction) {
            pauseBtn = document.createElement("button");
            pauseBtn.type = "button";
            pauseBtn.className = "vp-util-btn";
            pauseBtn.textContent = pauseAction.label || "Pause";
            pauseBtn.setAttribute("data-vp-action", pauseAction.action);
            registerActionEl(pauseAction.action, pauseBtn);
            bindDiscreteButton(pauseBtn, pauseAction.action);
            utilRight.appendChild(pauseBtn);
        }

        // --- Left thumb zone ---
        var leftZone = document.createElement("div");
        leftZone.className = "vp-left-zone";

        var dpadArmEls = {};
        var dpadSubEls = {};
        var dpadPointerId = null;
        var lastDpadEvent = null;

        if (leftMode === "dpad") {
            var dpad = document.createElement("div");
            dpad.className = "vp-dpad";
            dpad.setAttribute("role", "group");
            dpad.setAttribute("aria-label", "Direction pad");

            var ring = document.createElement("div");
            ring.className = "vp-dpad-ring";
            dpad.appendChild(ring);

            var dirs = [
                { dir: "up", action: "UP", glyph: "▲" },
                { dir: "down", action: "DOWN", glyph: "▼" },
                { dir: "left", action: "LEFT", glyph: "◀" },
                { dir: "right", action: "RIGHT", glyph: "▶" }
            ];
            for (var i = 0; i < dirs.length; i++) {
                var d = dirs[i];
                var arm = document.createElement("div");
                arm.className = "vp-dpad-arm";
                arm.setAttribute("data-dir", d.dir);
                arm.setAttribute("data-vp-action", d.action);

                var gl = document.createElement("span");
                gl.className = "vp-dpad-glyph";
                gl.textContent = d.glyph;
                arm.appendChild(gl);

                var sub = document.createElement("span");
                sub.className = "vp-dpad-sub";
                arm.appendChild(sub);

                dpad.appendChild(arm);
                dpadArmEls[d.dir] = arm;
                dpadSubEls[d.dir] = sub;
                registerActionEl(d.action, arm);
            }

            var center = document.createElement("div");
            center.className = "vp-dpad-center";
            dpad.appendChild(center);

            function resolveDpadActions(clientX, clientY) {
                var rect = dpad.getBoundingClientRect();
                var cx = rect.left + rect.width * 0.5;
                var cy = rect.top + rect.height * 0.5;
                var dx = clientX - cx;
                var dy = clientY - cy;
                var radius = Math.min(rect.width, rect.height) * 0.5;
                var dist = Math.hypot(dx, dy);
                if (dist < radius * 0.16) return [];

                var strict4 = cardinalOnly || (cardinalWhileActionHeld && isActionHeld(primaryButton.action));
                if (strict4) {
                    if (Math.abs(dx) >= Math.abs(dy)) {
                        return [dx >= 0 ? "RIGHT" : "LEFT"];
                    }
                    return [dy >= 0 ? "DOWN" : "UP"];
                }

                // 8-way with 22.5-degree sector thresholds (tan(22.5 deg) ~= 0.4142)
                var out = [];
                var ax = Math.abs(dx);
                var ay = Math.abs(dy);
                if (ax >= ay * 0.4142) out.push(dx >= 0 ? "RIGHT" : "LEFT");
                if (ay >= ax * 0.4142) out.push(dy >= 0 ? "DOWN" : "UP");
                return out;
            }

            dpad.addEventListener("pointerdown", function (e) {
                e.preventDefault();
                if (dpadPointerId !== null) return;
                if (dpad.setPointerCapture) {
                    try { dpad.setPointerCapture(e.pointerId); } catch (err) {}
                }
                dpadPointerId = e.pointerId;
                lastDpadEvent = { x: e.clientX, y: e.clientY };
                var acts = resolveDpadActions(e.clientX, e.clientY);
                setPointerActions(e.pointerId, dpad, acts);
            });

            dpad.addEventListener("pointermove", function (e) {
                if (dpadPointerId !== e.pointerId) return;
                e.preventDefault();
                lastDpadEvent = { x: e.clientX, y: e.clientY };
                setPointerActions(e.pointerId, dpad, resolveDpadActions(e.clientX, e.clientY));
            });

            function endDpad(e) {
                endPointer(e.pointerId, e.type !== "pointerup");
            }
            dpad.addEventListener("pointerup", endDpad);
            dpad.addEventListener("pointercancel", endDpad);
            dpad.addEventListener("lostpointercapture", endDpad);

            leftZone.appendChild(dpad);
        } else {
            var lrPad = document.createElement("div");
            lrPad.className = "vp-lr-pad";
            lrPad.setAttribute("role", "group");
            lrPad.setAttribute("aria-label", "Move left and right");

            var leftBtn = document.createElement("div");
            leftBtn.className = "vp-lr-btn";
            leftBtn.setAttribute("data-vp-action", "LEFT");
            leftBtn.innerHTML = '<span class="vp-lr-glyph">◀</span>';
            registerActionEl("LEFT", leftBtn);

            var rightBtn = document.createElement("div");
            rightBtn.className = "vp-lr-btn";
            rightBtn.setAttribute("data-vp-action", "RIGHT");
            rightBtn.innerHTML = '<span class="vp-lr-glyph">▶</span>';
            registerActionEl("RIGHT", rightBtn);

            lrPad.appendChild(leftBtn);
            lrPad.appendChild(rightBtn);

            function resolveLrAction(clientX) {
                var rect = lrPad.getBoundingClientRect();
                var mid = rect.left + rect.width * 0.5;
                return [clientX < mid ? "LEFT" : "RIGHT"];
            }

            lrPad.addEventListener("pointerdown", function (e) {
                e.preventDefault();
                if (lrPad.setPointerCapture) {
                    try { lrPad.setPointerCapture(e.pointerId); } catch (err) {}
                }
                setPointerActions(e.pointerId, lrPad, resolveLrAction(e.clientX));
            });
            lrPad.addEventListener("pointermove", function (e) {
                if (!pointers.has(e.pointerId)) return;
                e.preventDefault();
                setPointerActions(e.pointerId, lrPad, resolveLrAction(e.clientX));
            });
            function endLr(e) {
                endPointer(e.pointerId, e.type !== "pointerup");
            }
            lrPad.addEventListener("pointerup", endLr);
            lrPad.addEventListener("pointercancel", endLr);
            lrPad.addEventListener("lostpointercapture", endLr);

            leftZone.appendChild(lrPad);
        }

        // --- Right thumb zone ---
        var rightZone = document.createElement("div");
        rightZone.className = "vp-right-zone";

        var auxRow = null;
        var auxCaption = null;
        if (auxButtons.length > 0) {
            auxRow = document.createElement("div");
            auxRow.className = "vp-aux-row";
            auxCaption = document.createElement("span");
            auxCaption.className = "vp-aux-caption";
            auxCaption.setAttribute("aria-hidden", "true");
            auxRow.appendChild(auxCaption);
            for (var a = 0; a < auxButtons.length; a++) {
                var ab = auxButtons[a];
                var auxEl = document.createElement("button");
                auxEl.type = "button";
                auxEl.className = "vp-aux-btn";
                auxEl.textContent = ab.badge;
                auxEl.setAttribute("data-vp-action", ab.action);
                if (ab.ariaLabel) auxEl.setAttribute("aria-label", ab.ariaLabel);
                registerActionEl(ab.action, auxEl);
                bindDiscreteButton(auxEl, ab.action);
                auxRow.appendChild(auxEl);
            }
            rightZone.appendChild(auxRow);
        }

        var faceCluster = document.createElement("div");
        faceCluster.className = "vp-face-cluster";

        function buildFaceButton(spec, kindClass) {
            var btn = document.createElement("button");
            btn.type = "button";
            btn.className = "vp-face-btn " + kindClass;
            btn.setAttribute("data-vp-action", spec.action);

            var badge = document.createElement("span");
            badge.className = "vp-face-badge";
            badge.textContent = spec.badge || "";
            btn.appendChild(badge);

            var lbl = document.createElement("span");
            lbl.className = "vp-face-label";
            lbl.textContent = spec.label || "";
            btn.appendChild(lbl);

            registerActionEl(spec.action, btn);
            bindDiscreteButton(btn, spec.action);
            return { el: btn, badgeEl: badge, labelEl: lbl };
        }

        var secObj = null;
        if (secondaryButton) {
            secObj = buildFaceButton(secondaryButton, "vp-secondary");
            faceCluster.appendChild(secObj.el);
        }

        var priObj = buildFaceButton(primaryButton, "vp-primary");
        faceCluster.appendChild(priObj.el);

        rightZone.appendChild(faceCluster);

        stage.appendChild(utilLeft);
        stage.appendChild(utilRight);
        stage.appendChild(leftZone);
        stage.appendChild(rightZone);

        // Optional wake button for touch-capable devices currently in keyboard mode
        var wakeBtn = document.createElement("button");
        wakeBtn.type = "button";
        wakeBtn.className = "vp-wake-btn";
        var wakeLabelSpan = document.createElement("span");
        wakeLabelSpan.textContent = config.wakeLabel || "Ohjain";
        wakeBtn.innerHTML = SVG_GAMEPAD;
        wakeBtn.appendChild(wakeLabelSpan);
        wakeBtn.addEventListener("click", function () {
            setActive(true);
        });
        document.body.appendChild(wakeBtn);

        // Links and buttons that send no game action light up from their own pointer, like the pad does.
        // The browser's :active can stay set when the press switches fullscreen (seen in Firefox).
        function bindPressFeedback(el) {
            el.addEventListener("pointerdown", function () {
                el.classList.add("pressed");
            });
            ["pointerup", "pointercancel", "pointerleave"].forEach(function (type) {
                el.addEventListener(type, function () {
                    el.classList.remove("pressed");
                });
            });
        }

        function bindDiscreteButton(el, action) {
            el.addEventListener("pointerdown", function (e) {
                e.preventDefault();
                if (el.setPointerCapture) {
                    try { el.setPointerCapture(e.pointerId); } catch (err) {}
                }
                setPointerActions(e.pointerId, el, [action]);
                // If pressing A while D-pad is held diagonally during fielding, immediately snap to 4-way
                if (cardinalWhileActionHeld && action === primaryButton.action && dpadPointerId !== null && lastDpadEvent) {
                    setPointerActions(dpadPointerId, dpad, resolveDpadActions(lastDpadEvent.x, lastDpadEvent.y));
                }
            });
            function endBtn(e) {
                endPointer(e.pointerId, e.type !== "pointerup");
            }
            el.addEventListener("pointerup", endBtn);
            el.addEventListener("pointercancel", endBtn);
            el.addEventListener("lostpointercapture", endBtn);
        }

        function setActive(nextActive) {
            var val = !!nextActive;
            if (active === val && document.documentElement.getAttribute("data-vp-active") === String(val)) {
                return;
            }
            if (!val) releaseAll();
            active = val;
            document.documentElement.setAttribute("data-vp-active", val ? "true" : "false");
            onModeChange(val);
            requestAnimationFrame(function () {
                onResizeHint();
            });
        }

        // Prevent stuck keys on lifecycle transitions
        window.addEventListener("blur", releaseAll);
        document.addEventListener("visibilitychange", function () {
            if (document.hidden) releaseAll();
        });
        window.addEventListener("orientationchange", function () {
            releaseAll();
            setTimeout(onResizeHint, 120);
        });

        // Mark touch capability & initialize mode
        if (isTouchCapableDevice()) {
            document.documentElement.setAttribute("data-vp-touch-capable", "true");
        }
        setActive(isTouchPrimaryDevice());

        // Let the canvas finish the tap before showing the toolbar changes its bounds.
        if (!forcedOff) {
            stage.addEventListener("pointerup", function (e) {
                if (!active && e.pointerType === "touch" && e.target.tagName === "CANVAS") {
                    document.documentElement.setAttribute("data-vp-touch-capable", "true");
                    setActive(true);
                }
            }, { passive: true });
        }

        return {
            isActive: function () { return active; },
            setActive: setActive,
            releaseAll: releaseAll,
            armFullscreenNudge: function () {
                if (nudgeArmed) return;
                nudgeArmed = true;
                syncFullscreenButton();
            },
            onPhysicalKeyboard: function () {
                if (active && !forcedTouch) {
                    setActive(false);
                }
            },
            updateView: function (opts) {
                if (!opts) return;
                if (typeof opts.hidePad === "boolean") {
                    var wasHidden = document.documentElement.getAttribute("data-vp-pad-hidden") === "true";
                    if (opts.hidePad !== wasHidden) {
                        if (opts.hidePad) {
                            releaseControls(leftZone);
                            releaseControls(rightZone);
                            document.documentElement.setAttribute("data-vp-pad-hidden", "true");
                        } else {
                            document.documentElement.removeAttribute("data-vp-pad-hidden");
                        }
                        requestAnimationFrame(function () {
                            onResizeHint();
                        });
                    }
                }
                if (typeof opts.cardinalOnly === "boolean") {
                    cardinalOnly = opts.cardinalOnly;
                }
                if (typeof opts.watching === "boolean") {
                    stage.setAttribute("data-watching", opts.watching ? "true" : "false");
                }
                if (typeof opts.leftDimmed === "boolean") {
                    leftZone.classList.toggle("vp-dimmed", opts.leftDimmed);
                }
                if (typeof opts.leftHidden === "boolean") {
                    if (opts.leftHidden) releaseControls(leftZone);
                    leftZone.classList.toggle("vp-hidden", opts.leftHidden);
                }
                if (pauseBtn) {
                    if (typeof opts.showPause === "boolean") {
                        if (!opts.showPause) releaseControls(pauseBtn);
                        pauseBtn.classList.toggle("vp-hidden", !opts.showPause);
                    }
                    if (typeof opts.pauseLabel === "string") {
                        pauseBtn.textContent = opts.pauseLabel;
                    }
                }
                if (typeof opts.wakeLabel === "string") {
                    wakeLabelSpan.textContent = opts.wakeLabel;
                }
                if (opts.dpadSubs) {
                    ["up", "down", "left", "right"].forEach(function (dir) {
                        if (dpadSubEls[dir]) {
                            dpadSubEls[dir].textContent = opts.dpadSubs[dir] || "";
                        }
                    });
                }
                if (opts.dpadDimmed) {
                    ["up", "down", "left", "right"].forEach(function (dir) {
                        if (dpadArmEls[dir]) {
                            dpadArmEls[dir].classList.toggle("dimmed", !!opts.dpadDimmed[dir]);
                        }
                    });
                }
                if (priObj) {
                    if (opts.resetPrimary) releaseControls(priObj.el);
                    if (typeof opts.primaryBadge === "string") priObj.badgeEl.textContent = opts.primaryBadge;
                    if (typeof opts.primaryLabel === "string") priObj.labelEl.textContent = opts.primaryLabel;
                    if (typeof opts.primaryHidden === "boolean") {
                        if (opts.primaryHidden) releaseControls(priObj.el);
                        priObj.el.classList.toggle("vp-hidden", opts.primaryHidden);
                    }
                }
                if (secObj) {
                    if (typeof opts.secondaryBadge === "string") secObj.badgeEl.textContent = opts.secondaryBadge;
                    if (typeof opts.secondaryLabel === "string") secObj.labelEl.textContent = opts.secondaryLabel;
                    if (typeof opts.secondaryHidden === "boolean") {
                        if (opts.secondaryHidden) releaseControls(secObj.el);
                        secObj.el.classList.toggle("vp-hidden", opts.secondaryHidden);
                    }
                    if (typeof opts.secondaryDimmed === "boolean") secObj.el.classList.toggle("vp-dimmed", opts.secondaryDimmed);
                }
                if (auxRow && typeof opts.showAux === "boolean") {
                    if (!opts.showAux) releaseControls(auxRow);
                    auxRow.classList.toggle("vp-hidden", !opts.showAux);
                }
                if (auxCaption && typeof opts.auxLabel === "string") {
                    auxCaption.textContent = opts.auxLabel;
                }
            }
        };
    }

    global.VirtualPad = {
        create: createVirtualPad,
        isTouchPrimaryDevice: isTouchPrimaryDevice,
        isTouchCapableDevice: isTouchCapableDevice
    };
})(window);
