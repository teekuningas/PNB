#!/usr/bin/env python3
"""Probe the touch controls of the built game: playwright-python tools/visual/test_touch.py.

Serves the local WebAssembly build on loopback and uses real Chromium touch events. The game draws its own touch deck,
so a control is pressed where the last picture drew it, found by its words (or by its tool name for one that wears a
sign). The deck's gestures are held by the unit tier; this holds what only a browser can show: fingers reach the game by
name, long presses and native gestures do not, fullscreen opens inside the tap that asks, the picture fills the page
held either way, and touch, keyboards and gamepads hand over to each other. Also Help with every device, the walk-out's
pause and Skip, regular two-player matches against touch, and a Season started on Gamepad 2.
"""

import argparse
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from threading import Thread

from playwright.sync_api import sync_playwright


class QuietHandler(SimpleHTTPRequestHandler):
    def log_message(self, *_):
        pass


def touch(cdp, kind, *fingers):
    cdp.send("Input.dispatchTouchEvent", {"type": kind, "touchPoints": list(fingers)})


def controls(page):
    """What the last picture offered to press, by what each control says."""
    return page.evaluate("""() => {
        Module._pnb_wasm_publish_controls();
        return Object.fromEntries(window.pnbControls.map(c => [c.label, c]));
    }""")


def deck_is_out(page):
    return "deck pause" in controls(page)


def wait_for_control(page, label, there=True, timeout=5000):
    page.wait_for_function("""([label, there]) => {
        Module._pnb_wasm_publish_controls();
        return window.pnbControls.some(c => c.label === label) === there;
    }""", arg=[label, there], timeout=timeout)


def finger_on(page, label, finger, dx=0, dy=0):
    """A finger on the control that says `label`, `dx` and `dy` of its half size from its middle."""
    found = controls(page).get(label)
    assert found, f"nothing on screen says {label!r}"
    size = page.viewport_size
    return {"x": (found["x"] + found["w"] * (1 + dx) / 2) * size["width"],
            "y": (found["y"] + found["h"] * (1 + dy) / 2) * size["height"], "id": finger}


def press(page, label):
    wait_for_control(page, label)
    page.touchscreen.tap(*control_point(page, label))


def check_page(page):
    """The page is the picture, and native gestures stay off it."""
    size = page.viewport_size
    box = page.locator("#canvas").bounding_box()
    assert (box["x"], box["y"], box["width"], box["height"]) == (0, 0, size["width"], size["height"]), box
    for kind, event in (("TouchEvent", "touchstart"), ("MouseEvent", "contextmenu")):
        assert page.locator("#canvas").evaluate(f"""el =>
            !el.dispatchEvent(new {kind}('{event}', {{bubbles: true, cancelable: true}}))
        """), f"{event} on the picture is the game's"
        assert not page.locator("#loading-overlay a").evaluate(f"""el =>
            !el.dispatchEvent(new {kind}('{event}', {{bubbles: true, cancelable: true}}))
        """), f"{event} on a link is the browser's"


def check_fullscreen(page):
    """The button the game draws opens fullscreen inside the finger's own event, and a finger that slides off does not."""
    assert not page.evaluate("!!document.fullscreenElement")
    press(page, "deck fullscreen")
    page.wait_for_function("!!document.fullscreenElement", timeout=3000)
    page.wait_for_timeout(300)
    press(page, "deck fullscreen")
    page.wait_for_function("!document.fullscreenElement", timeout=3000)
    page.wait_for_timeout(300)


def check_play(page, cdp, url, html, screenshots, width, height):
    en = width > height
    words = ({"skip": "Skip", "pick": "Pick", "swing": "Swing", "cancel": "Cancel"} if en else
             {"skip": "Ohita", "pick": "Valitse", "swing": "Lyö", "cancel": "Peru"})
    page.route(url, lambda route: route.fulfill(content_type="text/html", body=html))
    page.goto(url)
    page.wait_for_function("window.__pnbReady && Module._pnb_wasm_get_ui_context() === 12")
    wait_for_control(page, words["skip"])
    assert "deck pad" not in controls(page), "nobody steers on a walk"
    check_page(page)
    if screenshots:
        page.screenshot(path=screenshots / f"return-{width}x{height}.png")

    # A held Skip does nothing until it lifts, and a finger the page takes away lifts nothing.
    skip = finger_on(page, words["skip"], 1)
    touch(cdp, "touchStart", skip)
    page.wait_for_timeout(300)
    touch(cdp, "touchCancel")
    page.wait_for_timeout(200)
    assert page.evaluate("Module._pnb_wasm_get_ui_context() === 12"), "a cancelled finger skips nothing"
    press(page, words["skip"])
    page.wait_for_function("Module._pnb_wasm_get_ui_context() !== 12", timeout=3000)

    # A moment later the super inning asks for a batter.
    wait_context(page, 4)
    press(page, words["pick"])
    wait_context(page, 3)
    wait_for_control(page, words["swing"])
    offered = controls(page)
    for label in ("deck pad", words["swing"], words["cancel"], "deck aim left", "deck aim right", "deck pause",
                  "deck fullscreen"):
        c = offered[label]
        assert min(c["w"] * width, c["h"] * height) >= 43.9, f"{label} is smaller than a finger: {c}"
        assert c["x"] >= 0 and c["y"] >= 0 and c["x"] + c["w"] <= 1 and c["y"] + c["h"] <= 1, f"{label} is off: {c}"
    if screenshots:
        page.screenshot(path=screenshots / f"play-{width}x{height}.png")

    # Two thumbs at once, one of them sliding; the page pauses under neither.
    touch(cdp, "touchStart", finger_on(page, "deck pad", 1, 0, -0.7), finger_on(page, "deck aim left", 2))
    page.wait_for_timeout(120)
    if screenshots:
        page.screenshot(path=screenshots / f"held-{width}x{height}.png")
    touch(cdp, "touchMove", finger_on(page, "deck pad", 1, 0.7, 0), finger_on(page, "deck aim left", 2))
    page.wait_for_timeout(120)
    touch(cdp, "touchEnd")
    assert page.evaluate("Module._pnb_wasm_get_ui_context() !== 10")

    press(page, "deck pause")
    wait_context(page, 10, 3000)
    assert not deck_is_out(page), "the pause card's own buttons are under the finger"
    assert "deck fullscreen" in controls(page), "fullscreen stays available on Pause"
    press(page, "Resume" if en else "Jatka")
    page.wait_for_function("Module._pnb_wasm_get_ui_context() !== 10", timeout=3000)
    check_fullscreen(page)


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
    assert not deck_is_out(page), "a desktop shows no deck"
    assert "deck fullscreen" in controls(page), "desktop browser offers the fullscreen button"
    page.mouse.click(*control_point(page, "deck fullscreen"))
    page.wait_for_function("!!document.fullscreenElement", timeout=3000)
    page.wait_for_timeout(200)
    page.mouse.click(*control_point(page, "deck fullscreen"))
    page.wait_for_function("!document.fullscreenElement", timeout=3000)
    page.wait_for_timeout(200)
    if screenshots:
        page.screenshot(path=screenshots / "return-desktop.png")
    page.wait_for_function("""cameraFrames.length === 2 && cameraFrames[1][0] &&
        JSON.stringify(cameraFrames[0]) !== JSON.stringify(cameraFrames[1])
    """)
    page.evaluate("""() => {
        // The game's frame runs first; the first look after it pauses still holds the frame before.
        const look = () => {
            if (Module._pnb_wasm_get_ui_context() === 10) window.pauseCameras = cameraFrames.slice();
            else requestAnimationFrame(look);
        };
        requestAnimationFrame(look);
    }""")
    page.keyboard.press("Escape")
    page.wait_for_function("window.pauseCameras", timeout=3000)
    before_pause, paused = page.evaluate("pauseCameras")
    assert paused == before_pause, f"pause changed camera: {before_pause} -> {paused}"
    page.wait_for_timeout(250)
    assert page.evaluate("cameraFrames[1]") == paused, "camera moved behind the pause card"
    if screenshots:
        page.screenshot(path=screenshots / "return-desktop-paused.png")
    page.keyboard.press("Escape")
    wait_context(page, 12, 3000)
    page.wait_for_function("pose => JSON.stringify(cameraFrames[1]) !== JSON.stringify(pose)", arg=paused)

    page.mouse.click(*control_point(page, "Skip"))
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
    """A point of the 1920x1080 design, for screens still drawn as it, fitted whole into the picture and centred."""
    box = page.locator("#canvas").bounding_box()
    scale = min(box["width"] / 1920, box["height"] / 1080)
    return (box["x"] + box["width"] / 2 + (x - 960) * scale, box["y"] + box["height"] / 2 + (y - 540) * scale)


# Quick Match opens on the catalog's first two clubs.
FIRST_CLUB = "Vankkurit"
SECOND_CLUB = "Huti"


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


HELP_WORDS = {
    "en": {"help": "Help", "controls": "Controls", "batting": "Batting", "next": "Next >", "back": "< Back"},
    "fi": {"help": "Ohjeet", "controls": "Ohjaus", "batting": "Lyöminen", "next": "Seuraava >", "back": "< Takaisin"},
}


def help_pane(page):
    """The reading pane as drawn: from beneath Help's lowest tab to above its Next button, or to the bottom of the
    picture where a short screen has Next in its top bar."""
    page.wait_for_timeout(120)
    box = page.locator("#canvas").bounding_box()
    page.evaluate("Module._pnb_wasm_publish_controls()")
    drawn = page.evaluate("window.pnbControls")
    words = next((w for w in HELP_WORDS.values() if any(c["label"] == w["next"] for c in drawn)), None)
    assert words, "Help shows its Next button"
    of = {c["label"]: c for c in drawn}
    tabs = [of[words["controls"]], of[words["batting"]]] + [c for c in drawn if c["label"] in ("About", "Tietoja")]
    above = max(t["y"] + t["h"] for t in tabs)
    below = of[words["next"]]["y"] if of[words["next"]]["y"] > above else 0.94
    top = box["y"] + (above + 0.03) * box["height"]
    bottom = box["y"] + (below - 0.03) * box["height"]
    return {"x": box["x"] + 0.2 * box["width"], "y": top, "width": 0.6 * box["width"], "height": bottom - top}


def help_capture(page):
    return page.screenshot(clip=help_pane(page))


def check_touch_help(page, cdp, screenshots, width, lang):
    words = HELP_WORDS[lang]

    def tap(label):
        page.touchscreen.tap(*control_point(page, label))
        page.wait_for_timeout(120)

    tap(words["help"])  # The front menu's Help.
    controls_page = help_capture(page)
    assert not deck_is_out(page), "a menu has no deck"
    if screenshots:
        page.screenshot(path=screenshots / f"help-{lang}-{width}.png")
    tap(words["next"])
    batting = help_capture(page)
    assert batting != controls_page
    pane = help_pane(page)
    x = pane["x"] + 0.5 * pane["width"]
    touch(cdp, "touchStart", {"x": x, "y": pane["y"] + 0.9 * pane["height"], "id": 1})
    page.wait_for_timeout(100)
    touch(cdp, "touchMove", {"x": x, "y": pane["y"] + 0.1 * pane["height"], "id": 1})
    page.wait_for_timeout(100)
    touch(cdp, "touchEnd")
    assert help_capture(page) != batting, "a swipe scrolls the reading pane"
    if screenshots:
        page.screenshot(path=screenshots / f"help-batting-scrolled-{lang}-{width}.png")
    tap(words["controls"])
    assert help_capture(page) == controls_page
    tap(words["batting"])
    assert help_capture(page) == batting, "returning to a page resets its reading position"
    tap(words["back"])
    control_point(page, words["help"])  # The front menu again.
    print(f"Touch Help passed ({lang}, {width}px)")


def check_desktop_help(browser, url):
    page = browser.new_page(viewport={"width": 960, "height": 540}, service_workers="block")
    page.goto(url + "?lang=en")
    page.wait_for_function("window.__pnbReady")
    page.mouse.click(*control_point(page, "Help"))
    controls_page = help_capture(page)
    page.keyboard.press("Enter", delay=80)
    batting = help_capture(page)
    assert batting != controls_page
    install_gamepad(page)
    page.evaluate("testPadButtons[4].pressed = true")  # Left shoulder: previous tab.
    page.wait_for_timeout(100)
    page.evaluate("testPadButtons[4].pressed = false")
    assert help_capture(page) == controls_page
    x, y = control_point(page, "Batting")
    around_tab = {"x": x - 40, "y": y - 12, "width": 80, "height": 24}
    before_hover = page.screenshot(clip=around_tab)
    page.mouse.move(x, y)
    page.wait_for_timeout(120)
    assert page.screenshot(clip=around_tab) != before_hover, "mouse highlights the inactive Batting tab"
    assert help_capture(page) == controls_page, "hover does not turn the page"
    page.mouse.click(x, y)
    assert help_capture(page) == batting
    page.close()
    print("Desktop mouse, keyboard and gamepad Help passed")


def check_seated_gamepad(browser, url, screenshots):
    page = browser.new_page(viewport={"width": 960, "height": 540}, service_workers="block")
    page.goto(url + "?lang=en")
    page.wait_for_function("window.__pnbReady")
    install_gamepad(page, 2)

    press_gamepad(page, 0)  # Quick Match.
    page.mouse.click(*control_point(page, "Choose Sides >"))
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
        page.mouse.click(*control_point(page, FIRST_CLUB))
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
    page.wait_for_function("window.__pnbReady")

    def tap(label):
        page.touchscreen.tap(*control_point(page, label))
        page.wait_for_timeout(200)

    tap("Quick Match")
    tap("Choose Sides >")
    if keyboard:
        page.keyboard.press("ArrowRight", delay=120)  # Keyboard takes Team 2.
        page.wait_for_timeout(200)
    else:
        install_gamepad(page)
        press_gamepad(page, 0, 15)  # Gamepad takes Team 2.
    device = "keyboard" if keyboard else "gamepad"
    if screenshots:
        page.screenshot(path=screenshots / f"touch-vs-{device}.png")
    tap("Batting Order >")
    tap("Continue")  # Team 1's order.
    tap("Continue")  # Team 2's.
    wait_context(page, 1, 5000)
    tap("Ready")  # The left captain, whose controls are then gone.
    tap("Ready")
    wait_context(page, 2)
    tap(SECOND_CLUB)  # Team 2 bats; touch fields.
    wait_context(page, 12)
    press(page, "Skip")
    page.wait_for_function("[6, 7, 8, 11].includes(Module._pnb_wasm_get_ui_context())", timeout=3000)
    page.wait_for_timeout(100)
    offered = controls(page)
    assert "deck pad" in offered and {"Pitch", "Throw", "Switch", "Drop"} & offered.keys(), offered.keys()
    assert "deck aim left" not in offered, "a fielder does not aim a bat"
    if screenshots:
        page.screenshot(path=screenshots / f"touch-fields-vs-{device}.png")
    page.close()
    print(f"Touch fields against {device} in a regular two-player match")


def check_seated_touch(page, url, screenshots):
    page.goto(url + "?lang=fi")
    page.wait_for_function("window.__pnbReady")

    def tap(label):
        page.touchscreen.tap(*control_point(page, label))
        page.wait_for_timeout(160)

    tap("Pikapeli")  # Quick Match.
    tap("Valitse puolet >")  # Choose Sides.
    if screenshots:
        page.screenshot(path=screenshots / "seated-touch-choose-sides.png")
    tap("Lyöntijärjestykseen >")  # Batting Order.
    tap("Jatka")  # Opening toss.
    wait_context(page, 1)
    tap("Valmis")  # Ready.
    page.wait_for_function("[2, 12].includes(Module._pnb_wasm_get_ui_context())", timeout=30000)
    if page.evaluate("Module._pnb_wasm_get_ui_context() === 2"):
        tap(FIRST_CLUB)
    wait_context(page, 12)

    install_gamepad(page)
    press_gamepad(page, 0)
    page.keyboard.press("Enter", delay=100)
    assert page.evaluate("Module._pnb_wasm_get_ui_context() === 12"), "unseated inputs cannot skip for touch"
    assert deck_is_out(page), "alternate input must not hide a seated team's touch controls"
    if screenshots:
        page.screenshot(path=screenshots / "seated-touch-still-visible.png")
    press(page, "Ohita")
    page.wait_for_function("Module._pnb_wasm_get_ui_context() !== 12", timeout=3000)
    print("Choose Sides preserves the seated touch deck")


def check_live_handoff(page, cdp, width, height):
    """At the plate, upright: the phone turns under a held thumb, then a gamepad and a finger take turns."""
    install_gamepad(page)
    touch(cdp, "touchStart", finger_on(page, "deck aim left", 1))
    page.wait_for_timeout(100)
    cdp.send("Emulation.setDeviceMetricsOverride", {
        "width": height, "height": width, "deviceScaleFactor": 1, "mobile": True,
        "screenOrientation": {"type": "landscapePrimary", "angle": 90},
    })
    page.wait_for_function("matchMedia('(orientation: landscape)').matches")
    page.wait_for_timeout(200)
    canvas = page.locator("#canvas").evaluate("el => [el.width, el.height, innerWidth, innerHeight]")
    assert canvas[0] == canvas[2] and canvas[1] == canvas[3], f"the picture turns with the page: {canvas}"
    touch(cdp, "touchEnd")
    assert deck_is_out(page)

    press_gamepad(page, 0, 9)  # Start pauses, and plays on.
    wait_context(page, 10, 3000)
    press_gamepad(page, 0, 9)
    page.wait_for_function("Module._pnb_wasm_get_ui_context() !== 10", timeout=3000)
    wait_for_control(page, "deck pause", there=False)  # The gamepad plays now.
    page.mouse.move(5, 5)
    page.touchscreen.tap(height / 2, width / 2)
    wait_for_control(page, "deck pause")  # A finger brings the deck back.
    print("Live rotation and gamepad-to-touch handoff passed")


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
                        page.wait_for_function("window.__pnbReady")
                        check_touch_help(page, cdp, screenshots, width, help_lang)
                    check_play(page, cdp, url + f"?lang={lang}", fixture, screenshots, width, height)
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
