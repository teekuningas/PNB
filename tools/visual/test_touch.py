#!/usr/bin/env python3
"""Probe the touch shell of the built game: playwright-python tools/visual/test_touch.py.

Serves the local WebAssembly build on loopback and uses real Chromium touch events. Checks Help with
mouse, keyboard, simulated gamepad and touch, including bilingual portrait and landscape reading. Drives
UI context changes directly for cancellation and long-press cases, then loads a real match for desktop
pause camera continuity and Skip, the two touch layouts, the live walk-out, rotation and gamepad-to-touch
pause handoff. Regular Quick Match setups check a held gamepad disconnect, reconnects and touch fielding
against keyboard or gamepad. Season starts a match on Gamepad 2.
"""

import argparse
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from operator import itemgetter
from pathlib import Path
from threading import Thread

from playwright.sync_api import sync_playwright


class QuietHandler(SimpleHTTPRequestHandler):
    def log_message(self, *_):
        pass


def center(page, selector, finger):
    box = page.locator(selector).bounding_box()
    assert box, f"not visible: {selector}"
    return {"x": box["x"] + box["width"] / 2, "y": box["y"] + box["height"] / 2, "id": finger}


def action(page, key, finger):
    return center(page, f'[data-vp-action="{key}"]', finger)


def touch(cdp, kind, *fingers):
    cdp.send("Input.dispatchTouchEvent", {"type": kind, "touchPoints": list(fingers)})


def expect_edges(page, *expected):
    actual = page.evaluate("window.keyEdges.splice(0)")
    assert sorted(actual, key=itemgetter(0)) == sorted(expected, key=itemgetter(0)), (
        f"expected {expected}, got {actual}"
    )


def check_pad(page, cdp):
    page.evaluate("""() => {
        window.keyEdges = [];
        const write = Module._pnb_wasm_set_virtual_key;
        Module._pnb_wasm_set_virtual_key = (key, down) => {
            keyEdges.push([key, down]);
            write(key, down);
        };
        pnbOnUiState(3, 1); // Batting
    }""")
    aim = action(page, "STRAFE_L", 1)
    aim_again = {**aim, "id": 2}
    primary = action(page, "ACTION", 3)
    cancel = action(page, "SECOND_ACTION", 4)
    touch(cdp, "touchStart", aim, aim_again, primary, cancel)
    expect_edges(page, [3, 1], [5, 1], [4, 1])

    page.evaluate("pnbOnUiState(6, 1)")  # Fielding: aim and Cancel disappear, Pitch stays.
    expect_edges(page, [3, -1], [4, -1])
    assert not page.locator('[data-vp-action="STRAFE_L"]').is_visible()
    assert page.locator('[data-vp-action="ACTION"]').evaluate("el => el.classList.contains('pressed')")
    page.evaluate("pnbOnUiState(3, 0)")  # Showing a control again cannot re-press it.
    expect_edges(page)
    assert "Lyö" in page.locator('[data-vp-action="ACTION"]').inner_text()
    touch(cdp, "touchEnd")
    expect_edges(page, [5, 0])

    pause = action(page, "PAUSE", 1)
    dpad = center(page, ".vp-dpad", 2)
    dpad["y"] -= page.locator(".vp-dpad").bounding_box()["height"] / 3
    touch(cdp, "touchStart", pause, dpad)
    expect_edges(page, [10, 1], [6, 1])
    page.evaluate("pnbOnUiState(9, 0)")  # Watching still offers Pause, not the direction pad.
    expect_edges(page, [6, -1])
    page.evaluate("pnbOnUiState(0, 0)")  # Menu hides Pause too.
    expect_edges(page, [10, -1])
    touch(cdp, "touchCancel")
    expect_edges(page)

    page.evaluate("pnbOnUiState(8, 1)")  # Chasing allows diagonals.
    dpad = center(page, ".vp-dpad", 1)
    held_up = {**dpad, "y": dpad["y"] - page.locator(".vp-dpad").bounding_box()["height"] / 3}
    page.evaluate("""() => {
        window.heldTouch = null;
        window.addEventListener('touchstart', e => {
            window.heldTouch = {trusted: e.isTrusted, canceled: e.defaultPrevented};
        }, {passive: true, once: true});
    }""")
    touch(cdp, "touchStart", held_up)
    page.wait_for_timeout(1100)
    assert page.evaluate("window.heldTouch") == {"trusted": True, "canceled": True}
    expect_edges(page, [6, 1])
    for selector, canceled in (
        ("#canvas", True), ("[data-vp-action='ACTION']", True), ("#game-stage a", False),
        ("#game-stage button[aria-label='Fullscreen']", False), ("#loading-overlay a", False),
    ):
        assert page.locator(selector).evaluate("""el =>
            !el.dispatchEvent(new TouchEvent('touchstart', {bubbles: true, cancelable: true}))
        """) == canceled, selector
    # Browser and emulator long presses do not all synthesize this event in automation.
    for selector, canceled in ((".vp-dpad", True), ("#canvas", True), ("#game-stage a", False)):
        assert page.locator(selector).evaluate("""el =>
            !el.dispatchEvent(new MouseEvent('contextmenu', {bubbles: true, cancelable: true}))
        """) == canceled, selector
    touch(cdp, "touchEnd")
    expect_edges(page, [6, 0])

    touch(cdp, "touchStart", dpad)
    expect_edges(page)
    moved = {**dpad, "x": dpad["x"] + 30, "y": dpad["y"] - 30}
    touch(cdp, "touchMove", moved)
    expect_edges(page, [6, 1], [9, 1])
    page.evaluate("window.dispatchEvent(new Event('orientationchange'))")
    expect_edges(page, [6, -1], [9, -1])
    touch(cdp, "touchMove", dpad)
    touch(cdp, "touchMove", moved)
    touch(cdp, "touchEnd")
    expect_edges(page)

    page.evaluate("pnbOnUiState(3, 1)")
    primary = action(page, "ACTION", 1)
    touch(cdp, "touchStart", primary)
    expect_edges(page, [5, 1])
    page.evaluate("pnbOnUiState(12, 1)")  # Return owns a new gesture on the primary button.
    expect_edges(page, [5, -1])
    assert "Skip" in page.locator('[data-vp-action="ACTION"]').inner_text()
    touch(cdp, "touchEnd")
    expect_edges(page)
    page.evaluate("pnbOnUiState(3, 1)")

    aim = action(page, "STRAFE_L", 1)
    touch(cdp, "touchStart", aim)
    touch(cdp, "touchCancel")
    expect_edges(page, [3, 1], [3, -1])
    touch(cdp, "touchStart", aim)
    page.evaluate("pnbOnExternalController()")
    expect_edges(page, [3, 1], [3, -1])
    assert not page.evaluate("__pnbPad.isActive()")
    touch(cdp, "touchEnd")
    expect_edges(page)


def check_return(page, cdp, url, html, screenshots, width, height):
    page.route(url, lambda route: route.fulfill(content_type="text/html", body=html))
    page.goto(url)
    page.wait_for_function("window.__pnbReady && Module._pnb_wasm_get_ui_context() === 12")
    primary = page.locator('[data-vp-action="ACTION"]')
    canvas = page.locator("#canvas")
    assert not page.locator(".vp-dpad").is_visible()
    assert ("Ohita" if height > width else "Skip") in primary.inner_text()
    before = canvas.bounding_box()
    anchor = primary.bounding_box()
    if screenshots:
        page.screenshot(path=screenshots / f"return-{width}x{height}.png")

    if width > height:
        primary.tap()
        timeout = 3000
    else:
        # A held Skip does not act until released. Let this walk complete on its own.
        touch(cdp, "touchStart", action(page, "ACTION", 1))
        page.wait_for_timeout(300)
        assert page.evaluate("Module._pnb_wasm_get_ui_context() === 12")
        timeout = 45000
    page.wait_for_function("Module._pnb_wasm_get_ui_context() === 3", timeout=timeout)
    if height > width:
        assert not primary.evaluate("el => el.classList.contains('pressed')")
        touch(cdp, "touchEnd")
    assert before == canvas.bounding_box()
    page.wait_for_function("""anchor => {
        const r = document.querySelector('[data-vp-action="ACTION"]').getBoundingClientRect();
        return Object.keys(anchor).every(key => r[key] === anchor[key]);
    }""", arg=anchor, timeout=1000)
    assert before["width"] >= min(378, width) and before["height"] >= min(283, height), before
    for label in page.locator(".vp-face-label").all():
        if label.is_visible():
            assert label.evaluate("el => el.scrollWidth <= el.clientWidth"), label.inner_text()
    for selector in (".vp-aux-btn", ".vp-util-btn"):
        for control in page.locator(selector).all():
            if not control.is_visible():
                continue
            box = control.bounding_box()
            assert box["height"] >= 48 and box["width"] >= 48, box
            assert box["y"] >= 0 and box["y"] + box["height"] <= height, box
            assert control.evaluate("""el => {
                const r = el.getBoundingClientRect();
                return [r.top + 1, r.bottom - 1].every(y =>
                    el.contains(document.elementFromPoint(r.left + r.width / 2, y)));
            }"""), f"target not reachable at its edges: {box}"
    if screenshots:
        page.screenshot(path=screenshots / f"play-{width}x{height}.png")


def check_desktop_return(browser, url, html, screenshots):
    page = browser.new_page(viewport={"width": 960, "height": 540}, service_workers="block")
    page.add_init_script("""(() => {
        const gl = WebGLRenderingContext.prototype;
        const location = gl.getUniformLocation;
        const vec3 = gl.uniform3f;
        const names = new WeakMap();
        let eye;
        window.cameraFrames = [];
        gl.getUniformLocation = function (program, name) {
            const result = location.call(this, program, name);
            if (result !== null) names.set(result, name);
            return result;
        };
        gl.uniform3f = function (uniform, x, y, z) {
            if (names.get(uniform) === 'u_camera_pos') eye = [x, y, z];
            if (names.get(uniform) === 'u_cam_forward') {
                cameraFrames.push([eye, [x, y, z]]);
                if (cameraFrames.length > 2) cameraFrames.shift();
            }
            vec3.call(this, uniform, x, y, z);
        };
    })();""")
    page.route(url, lambda route: route.fulfill(content_type="text/html", body=html))
    page.goto(url)
    page.wait_for_function("window.__pnbReady && Module._pnb_wasm_get_ui_context() === 12")
    assert not page.locator('[data-vp-action="ACTION"]').is_visible()
    if screenshots:
        page.screenshot(path=screenshots / "return-desktop.png")
    page.wait_for_function("""cameraFrames.length === 2 && cameraFrames[1][0] &&
        JSON.stringify(cameraFrames[0]) !== JSON.stringify(cameraFrames[1])
    """)
    page.evaluate("""() => {
        const onState = pnbOnUiState;
        window.pnbOnUiState = (...args) => {
            if (args[0] === 10) window.pauseCameras = cameraFrames.slice();
            onState(...args);
        };
    }""")
    page.keyboard.press("Escape")
    wait_context(page, 10, 3000)
    before_pause, paused = page.evaluate("pauseCameras")
    assert paused == before_pause, f"pause changed camera: {before_pause} -> {paused}"
    page.wait_for_timeout(250)
    assert page.evaluate("cameraFrames[1]") == paused, "camera moved behind the pause card"
    if screenshots:
        page.screenshot(path=screenshots / "return-desktop-paused.png")
    page.keyboard.press("Escape")
    wait_context(page, 12, 3000)
    page.wait_for_function("pose => JSON.stringify(cameraFrames[1]) !== JSON.stringify(pose)", arg=paused)

    # Center of the wide-layout canvas Skip button, in the 1920x1080 HUD.
    canvas = page.locator("#canvas").bounding_box()
    page.mouse.click(canvas["x"] + canvas["width"] * 1758 / 1920,
                     canvas["y"] + canvas["height"] * 52 / 1080)
    page.wait_for_function("Module._pnb_wasm_get_ui_context() === 3", timeout=3000)
    page.close()
    print("Desktop walk-out pause camera and canvas Skip passed")


def install_gamepad(page, count=1):
    page.evaluate("""count => {
        window.testPads = Array.from({length: count}, (_, index) => ({
            index, connected: true, axes: [0, 0, 0, 0],
            buttons: Array.from({length: 16}, () => ({pressed: false, value: 0}))
        }));
        window.testPadButtons = testPads[0].buttons;
        Object.defineProperty(navigator, "getGamepads", {
            value: () => testPads.map(pad => pad.connected ? pad : null)
        });
    }""", count)


def press_gamepad(page, pad, button=0):
    page.evaluate("([pad, button]) => { testPads[pad].buttons[button].pressed = true; }", [pad, button])
    page.wait_for_timeout(120)
    page.evaluate("([pad, button]) => { testPads[pad].buttons[button].pressed = false; }", [pad, button])
    page.wait_for_timeout(160)


def wait_context(page, expected, timeout=30000):
    page.wait_for_function(
        "expected => Module._pnb_wasm_get_ui_context() === expected", arg=expected, timeout=timeout
    )


def canvas_point(page, x, y):
    box = page.locator("#canvas").bounding_box()
    scale = box["width"] / 1920
    virtual_height = box["height"] / scale
    return box["x"] + x * scale, box["y"] + (y + (virtual_height - 1080) / 2) * scale


def control_point(page, label):
    """Where the control that says `label` was last drawn: the centre a finger presses, in page pixels."""
    found = page.evaluate("""label => {
        Module._pnb_wasm_publish_controls();
        return window.pnbControls.find(c => c.label === label) || null;
    }""", label)
    assert found, f"nothing on screen says {label!r}"
    box = page.locator("#canvas").bounding_box()
    return (box["x"] + (found["x"] + found["w"] / 2) * box["width"],
            box["y"] + (found["y"] + found["h"] / 2) * box["height"])


def help_capture(page, top, bottom):
    page.wait_for_timeout(120)
    x, y = canvas_point(page, 146, top)
    right, lower = canvas_point(page, 1560, bottom)
    return page.screenshot(clip={"x": x, "y": y, "width": right - x, "height": lower - y})


def check_touch_help(page, cdp, screenshots, width, lang):
    def tap(x, y):
        page.touchscreen.tap(*canvas_point(page, x, y))

    page.touchscreen.tap(*control_point(page, "Help" if lang == "en" else "Ohjeet"))  # The front menu's Help.
    controls = help_capture(page, 142, 208)
    for selector in (".vp-dpad", "[data-vp-action='ACTION']", "[data-vp-action='PAUSE']"):
        assert not page.locator(selector).is_visible(), selector
    if screenshots:
        page.screenshot(path=screenshots / f"help-{lang}-{width}.png")
    tap(1664, 947)  # Next.
    batting = help_capture(page, 142, 208)
    assert batting != controls
    body = help_capture(page, 230, 835)
    x, y = canvas_point(page, 760, 760)
    _, up = canvas_point(page, 760, 360)
    touch(cdp, "touchStart", {"x": x, "y": y, "id": 1})
    page.wait_for_timeout(100)
    touch(cdp, "touchMove", {"x": x, "y": up, "id": 1})
    page.wait_for_timeout(100)
    touch(cdp, "touchEnd")
    assert help_capture(page, 230, 835) != body, "a swipe scrolls the reading pane"
    if screenshots:
        page.screenshot(path=screenshots / f"help-batting-scrolled-{lang}-{width}.png")
    tap(440, 73)  # Controls tab.
    assert help_capture(page, 142, 208) == controls
    tap(700, 73)  # Batting tab.
    assert help_capture(page, 230, 835) == body, "returning to a page resets its reading position"
    tap(148, 67)  # Canvas Back.
    assert help_capture(page, 142, 208) != batting
    print(f"Touch Help passed ({lang}, {width}px)")


def check_desktop_help(browser, url):
    page = browser.new_page(viewport={"width": 960, "height": 540}, service_workers="block")
    page.goto(url + "?lang=en")
    page.wait_for_function("window.__pnbReady")
    page.mouse.click(*canvas_point(page, 1094, 664))
    controls = help_capture(page, 142, 208)
    page.keyboard.press("Enter", delay=80)
    batting = help_capture(page, 142, 208)
    assert batting != controls
    install_gamepad(page)
    page.evaluate("testPadButtons[4].pressed = true")  # Left shoulder: previous tab.
    page.wait_for_timeout(100)
    page.evaluate("testPadButtons[4].pressed = false")
    assert help_capture(page, 142, 208) == controls
    before_hover = help_capture(page, 36, 112)
    page.mouse.move(*canvas_point(page, 700, 73))
    assert help_capture(page, 36, 112) != before_hover, "mouse highlights the inactive Batting tab"
    assert help_capture(page, 142, 208) == controls, "hover does not turn the page"
    page.mouse.click(*canvas_point(page, 700, 73))
    assert help_capture(page, 142, 208) == batting
    page.close()
    print("Desktop mouse, keyboard and gamepad Help passed")


def check_seated_gamepad(browser, url, screenshots):
    page = browser.new_page(viewport={"width": 960, "height": 540}, service_workers="block")
    page.goto(url + "?lang=en")
    page.wait_for_function("window.__pnbReady")
    install_gamepad(page, 2)

    press_gamepad(page, 0)  # Quick Match.
    page.mouse.click(*canvas_point(page, 1624, 856))  # Choose Sides.
    page.wait_for_timeout(160)
    if screenshots:
        page.screenshot(path=screenshots / "seated-gamepad-choose-sides.png")
    press_gamepad(page, 0)  # Batting Order.
    press_gamepad(page, 0)  # Opening toss.
    wait_context(page, 1)  # Grip.
    press_gamepad(page, 0)
    # If the AI wins the toss, it chooses immediately. Otherwise the player chooses.
    page.wait_for_function("[2, 12].includes(Module._pnb_wasm_get_ui_context())", timeout=30000)
    if page.evaluate("Module._pnb_wasm_get_ui_context() === 2"):
        page.mouse.click(*canvas_point(page, 460, 330))
    wait_context(page, 12)  # The first walk-out in a regular match.
    page.keyboard.press("Enter", delay=100)
    press_gamepad(page, 1)
    assert page.evaluate("Module._pnb_wasm_get_ui_context() === 12"), "unseated devices can't Skip the walk-out"
    page.evaluate("testPadButtons[0].pressed = true")
    page.wait_for_timeout(220)
    page.evaluate("testPads[0].connected = false")
    press_gamepad(page, 1)
    assert page.evaluate("Module._pnb_wasm_get_ui_context() === 12"), (
        "unplugging a held pad must neither trigger Skip nor hand the seat to another controller"
    )
    page.evaluate("testPadButtons[0].pressed = false; testPads[0].connected = true")
    page.wait_for_timeout(160)
    press_gamepad(page, 0)
    page.wait_for_function("Module._pnb_wasm_get_ui_context() !== 12", timeout=3000)
    if screenshots:
        page.screenshot(path=screenshots / "seated-gamepad-resumed.png")
    page.close()
    print("Choose Sides ownership and seated gamepad reconnect passed")


def check_season_controller(browser, url, screenshots):
    page = browser.new_page(viewport={"width": 960, "height": 540}, service_workers="block")
    page.goto(url + "?lang=en")
    page.wait_for_function("window.__pnbReady")
    install_gamepad(page, 2)
    press_gamepad(page, 1, 13)  # Down to Season.
    for _ in range(4):  # Season, New, club, Start.
        press_gamepad(page, 1)
    for _ in range(4):  # Standings -> Schedule -> Playoffs -> Stats -> Settings.
        press_gamepad(page, 1, 5)
    if screenshots:
        page.screenshot(path=screenshots / "season-settings.png")
    press_gamepad(page, 1)  # Play Match, still focused in the dock.
    if screenshots:
        page.screenshot(path=screenshots / "season-controller.png")
    press_gamepad(page, 1)  # Choose Controller.
    press_gamepad(page, 0)
    page.wait_for_timeout(1200)
    assert page.evaluate("Module._pnb_wasm_get_ui_context() === 0"), "only the chosen pad accepts the lineup"
    press_gamepad(page, 1)
    wait_context(page, 1, 5000)
    page.close()
    print("Season keeps Gamepad 2 from the hub through the lineup")


def check_mixed_match(browser, url, screenshots, keyboard):
    page = browser.new_page(viewport={"width": 844, "height": 390}, has_touch=True,
                            is_mobile=True, service_workers="block")
    page.goto(url + "?lang=en")
    page.wait_for_function("window.__pnbReady && __pnbPad.isActive()")

    def tap(x, y):
        page.touchscreen.tap(*canvas_point(page, x, y))
        page.wait_for_timeout(200)

    page.touchscreen.tap(*control_point(page, "Quick Match"))
    page.wait_for_timeout(200)
    tap(1624, 856)
    if keyboard:
        page.keyboard.press("ArrowRight", delay=120)  # Keyboard takes Team 2.
        page.wait_for_timeout(200)
    else:
        install_gamepad(page)
        press_gamepad(page, 0, 15)  # Gamepad takes Team 2.
    device = "keyboard" if keyboard else "gamepad"
    if screenshots:
        page.screenshot(path=screenshots / f"touch-vs-{device}.png")
    tap(960, 852)
    tap(960, 876)
    tap(960, 876)
    wait_context(page, 1, 5000)
    tap(460, 300)
    tap(1460, 300)
    wait_context(page, 2)
    tap(1460, 330)  # Team 2 bats; touch fields.
    wait_context(page, 12)
    page.locator('[data-vp-action="ACTION"]').tap(timeout=3000)
    page.wait_for_function("[6, 7, 8, 11].includes(Module._pnb_wasm_get_ui_context())", timeout=3000)
    assert page.locator('[data-vp-action="ACTION"]').inner_text() in ("Pitch", "Throw", "Switch", "Drop")
    assert not page.locator('[data-vp-action="STRAFE_L"]').is_visible()
    if screenshots:
        page.screenshot(path=screenshots / f"touch-fields-vs-{device}.png")
    page.close()
    print(f"Touch fields against {device} in a regular two-player match")


def check_seated_touch(page, url, screenshots):
    page.goto(url + "?lang=fi")
    page.wait_for_function("window.__pnbReady && __pnbPad.isActive()")

    def tap(x, y):
        page.touchscreen.tap(*canvas_point(page, x, y))
        page.wait_for_timeout(160)

    page.touchscreen.tap(*control_point(page, "Pikapeli"))  # Quick Match.
    page.wait_for_timeout(160)
    tap(1624, 856)  # Choose Sides.
    if screenshots:
        page.screenshot(path=screenshots / "seated-touch-choose-sides.png")
    tap(960, 852)  # Batting Order.
    tap(960, 876)  # Opening toss.
    wait_context(page, 1)
    tap(460, 300)  # Ready.
    page.wait_for_function("[2, 12].includes(Module._pnb_wasm_get_ui_context())", timeout=30000)
    if page.evaluate("Module._pnb_wasm_get_ui_context() === 2"):
        tap(460, 330)
    wait_context(page, 12)

    install_gamepad(page)
    press_gamepad(page, 0)
    page.keyboard.press("Enter", delay=100)
    assert page.evaluate("Module._pnb_wasm_get_ui_context() === 12"), "unseated inputs cannot skip for touch"
    skip = page.locator('[data-vp-action="ACTION"]')
    assert skip.is_visible(), "alternate input must not hide a seated team's touch controls"
    if screenshots:
        page.screenshot(path=screenshots / "seated-touch-still-visible.png")
    skip.tap()
    page.wait_for_function("Module._pnb_wasm_get_ui_context() !== 12", timeout=3000)
    print("Choose Sides preserves the seated touch deck")


def check_live_handoff(page, cdp, width, height):
    # A moment after the walk-out the super inning offers the next batter (Pick, Next), and aiming hides until he is
    # picked. Pick him, so batting holds still for the handoff instead of racing the offer.
    wait_context(page, 4)
    page.locator('[data-vp-action="ACTION"]').tap()
    wait_context(page, 3)
    install_gamepad(page)
    aim = page.locator('[data-vp-action="STRAFE_L"]')
    aim.tap(trial=True)  # Wait for a stable, hittable target before sending raw touch coordinates.
    touch(cdp, "touchStart", action(page, "STRAFE_L", 1))
    page.wait_for_function("el => el.classList.contains('pressed')", arg=aim.element_handle(), timeout=3000)
    cdp.send("Emulation.setDeviceMetricsOverride", {
        "width": height, "height": width, "deviceScaleFactor": 1, "mobile": True,
        "screenOrientation": {"type": "landscapePrimary", "angle": 90},
    })
    page.wait_for_function("matchMedia('(orientation: landscape)').matches")
    page.wait_for_function("""!document.querySelector('[data-vp-action="STRAFE_L"]').classList.contains('pressed')""")
    touch(cdp, "touchEnd")

    # Feed the actual WASM gamepad polling path, not the shell's handoff callback.
    page.evaluate("testPadButtons[9].pressed = true")  # Start
    page.wait_for_function("!__pnbPad.isActive()")
    page.evaluate("testPadButtons[9].pressed = false")
    page.wait_for_function("Module._pnb_wasm_get_ui_context() === 10")
    page.locator(".vp-wake-btn").tap()
    page.wait_for_function("__pnbPad.isActive()")
    page.locator('[data-vp-action="PAUSE"]').tap()
    page.wait_for_function("Module._pnb_wasm_get_ui_context() !== 10")
    print("Live rotation and gamepad-to-touch pause handoff passed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--screenshots", type=Path)
    screenshots = parser.parse_args().screenshots
    if screenshots:
        screenshots.mkdir(parents=True, exist_ok=True)
    site = Path(__file__).resolve().parents[2] / "dist/web"
    assert (site / "play/build-id").is_file(), "build the browser game first"
    html = (site / "play/index.html").read_text()
    assert html.count("window.Module = {") == 1, "cannot set fixture arguments in the browser shell"
    fixture = html.replace(
        "window.Module = {",
        'window.Module = { arguments: ["--fixture", "super-inning", "--control1", "0", "--control2", "2"],',
    )
    with ThreadingHTTPServer(("127.0.0.1", 0), partial(QuietHandler, directory=site)) as server:
        Thread(target=server.serve_forever, daemon=True).start()
        try:
            with sync_playwright() as playwright:
                browser = playwright.chromium.launch(
                    args=["--enable-unsafe-swiftshader", "--use-gl=angle", "--use-angle=swiftshader"]
                )
                url = f"http://127.0.0.1:{server.server_port}/play/"
                check_seated_gamepad(browser, url, screenshots)
                check_season_controller(browser, url, screenshots)
                for keyboard in (False, True):
                    check_mixed_match(browser, url, screenshots, keyboard)
                check_desktop_help(browser, url)
                check_desktop_return(browser, url + "?lang=en", fixture, screenshots)
                for width, height in ((667, 375), (390, 844)):
                    context = browser.new_context(
                        viewport={"width": width, "height": height},
                        has_touch=True, is_mobile=True, service_workers="block",
                    )
                    page = context.new_page()
                    errors = []
                    page.on("pageerror", lambda error: errors.append(str(error)))
                    lang = "en" if width > height else "fi"
                    cdp = context.new_cdp_session(page)
                    for help_lang in ("fi" if lang == "en" else "en", lang):
                        page.goto(url + f"?lang={help_lang}")
                        page.wait_for_function("window.__pnbReady && __pnbPad.isActive()")
                        check_touch_help(page, cdp, screenshots, width, help_lang)
                    check_pad(page, cdp)
                    check_return(page, cdp, url + f"?lang={lang}",
                                 fixture, screenshots, width, height)
                    if height > width:
                        check_live_handoff(page, cdp, width, height)
                        seated_page = context.new_page()
                        seated_page.on("pageerror", lambda error: errors.append(str(error)))
                        check_seated_touch(seated_page, url, screenshots)
                        seated_page.close()
                    assert not errors, errors
                    print(f"Touch lifecycle passed at {width} x {height}")
                    context.close()
                browser.close()
        finally:
            server.shutdown()


if __name__ == "__main__":
    main()
