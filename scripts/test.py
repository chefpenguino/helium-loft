#!/usr/bin/env python3
"""Checks that Spaces work, by using the browser with mouse and keyboard.

Needs xdotool, the websocket-client package, and an X server for itself:
    xvfb-run -s '-screen 0 1280x800x24' scripts/test.py path/to/helium
"""
import base64
import io
import json
import os
import subprocess
import sys
import tempfile
import time
import urllib.request
import wave

import websocket

PORT = 9333
PREFERENCES = {
    'helium': {
        # Helium's tabs were at the top. The sidebar has to show up anyway.
        'browser': {'layout': 0},
        'completed_onboarding': True,
        'services': {'user_consented': False, 'schema_version': 1},
    },
    'vertical_tabs': {'collapsed_state': False, 'uncollapsed_width': 200},
}


def request(path, method='GET'):
    url = f'http://127.0.0.1:{PORT}/json/{path}'
    with urllib.request.urlopen(urllib.request.Request(url, method=method), timeout=10) as response:
        return json.load(response)


def command(url, method, **params):
    socket = websocket.create_connection(url, timeout=10, suppress_origin=True)
    try:
        socket.send(json.dumps({'id': 1, 'method': method, 'params': params}))
        while True:
            message = json.loads(socket.recv())
            if message.get('id') == 1:
                return message.get('result', {})
    finally:
        socket.close()


def xdotool(*args):
    subprocess.run(['xdotool', *map(str, args)], check=True)
    time.sleep(1)


def drag(x, start, end):
    steps = [start, start - 15 if end < start else start + 15, (start + end) // 2, end]
    moves = [arg for y in steps[1:] for arg in ('mousemove', x, y, 'sleep', 0.3)]
    xdotool('mousemove', x, start, 'mousedown', 1, 'sleep', 0.2, *moves, 'mouseup', 1)


def open_tab(title):
    request(f'new?data:text/html,<title>{title}</title>', 'PUT')
    time.sleep(1)


def evaluate(page, expression):
    result = command(page['webSocketDebuggerUrl'], 'Runtime.evaluate', expression=expression,
                     userGesture=True)
    return result.get('result', {}).get('value')


def active_tab():
    for page in request('list'):
        if page['type'] == 'page' and evaluate(page, 'document.visibilityState') == 'visible':
            return page['title']
    return None


def evaluate_in(title, expression):
    return evaluate(next(page for page in request('list') if page['title'] == title), expression)


def play_silence(title):
    file = io.BytesIO()
    with wave.open(file, 'wb') as sound:
        sound.setnchannels(1)
        sound.setsampwidth(1)
        sound.setframerate(8000)
        sound.writeframes(b'\x80' * 8000 * 10)
    url = 'data:audio/wav;base64,' + base64.b64encode(file.getvalue()).decode()
    evaluate_in(title, f'window.audio = new Audio("{url}"); audio.loop = true; audio.play(); 0')
    time.sleep(1)


def choose_from_space_menu(item):
    xdotool('mousemove', 178, 47, 'click', 1)
    xdotool('key', *['Down'] * item, 'Return')


def tabs_of_space():
    """Goes through the tabs with Ctrl+Tab, which stays within a space."""
    titles = [active_tab()]
    while True:
        xdotool('key', 'ctrl+Tab')
        title = active_tab()
        if title in titles:
            return set(titles)
        titles.append(title)


class Browser:

    def __init__(self, binary, profile, *args):
        self.process = subprocess.Popen([
            binary, '--ozone-platform=x11', '--window-position=0,0', '--window-size=1280,800',
            '--force-device-scale-factor=1', '--no-first-run', '--no-default-browser-check',
            '--class=loft-test',
            f'--user-data-dir={profile}', f'--remote-debugging-port={PORT}',
            '--remote-allow-origins=*', *args
        ])
        for _ in range(60):
            time.sleep(1)
            try:
                if active_tab():
                    break
            except OSError:
                pass
        else:
            sys.exit('The browser did not start')
        xdotool('search', '--sync', '--onlyvisible', '--class', 'loft-test', 'windowfocus')

    def quit(self):
        command(request('version')['webSocketDebuggerUrl'], 'Browser.close')
        code = self.process.wait(timeout=30)
        assert code == 0, f'The browser quit with {code}'


def expect(what, actual, expected):
    print('ok  ' if actual == expected else 'FAIL', what, flush=True)
    assert actual == expected, f'{actual} instead of {expected}'


def main():
    binary = os.path.abspath(sys.argv[1])
    with tempfile.TemporaryDirectory() as profile:
        os.mkdir(f'{profile}/Default')
        with open(f'{profile}/Default/Preferences', 'w', encoding='utf-8') as file:
            json.dump(PREFERENCES, file)

        browser = Browser(binary, profile, 'data:text/html,<title>Mail</title>')
        open_tab('Calendar')

        # The row for a new space is at the bottom of the sidebar.
        xdotool('mousemove', 60, 782)
        xdotool('click', 1)
        xdotool('type', 'Work')
        xdotool('key', 'Return')
        new_tab = active_tab()
        open_tab('Code')
        open_tab('Design')
        expect('a new space has its own tabs', tabs_of_space(), {new_tab, 'Code', 'Design'})

        xdotool('key', 'ctrl+alt+1')
        expect('the first space has kept its tabs', tabs_of_space(), {'Mail', 'Calendar'})
        xdotool('key', 'ctrl+alt+Right')
        expect('the shortcut goes to the next space', tabs_of_space(), {new_tab, 'Code', 'Design'})

        # Buttons 6 and 7 are a wheel that is pushed to the side.
        xdotool('mousemove', 100, 500, 'click', 6)
        expect('scrolling to the left goes back', tabs_of_space(), {'Mail', 'Calendar'})
        xdotool('mousemove', 100, 500, 'click', 7)
        expect('scrolling to the right goes on', tabs_of_space(), {new_tab, 'Code', 'Design'})

        browser.quit()
        browser = Browser(binary, profile, '--restore-last-session')
        expect('a restart restores the space', tabs_of_space(), {new_tab, 'Code', 'Design'})
        xdotool('key', 'ctrl+alt+1')
        expect('a restart restores the other one', tabs_of_space(), {'Mail', 'Calendar'})

        for _ in range(2):
            xdotool('key', 'ctrl+w')
        expect('closing all tabs stays in the space', tabs_of_space(), {new_tab})
        xdotool('key', 'ctrl+alt+2')
        expect('closing all tabs leaves others alone', tabs_of_space(), {new_tab, 'Code', 'Design'})

        # The third tab, and the name of the space.
        drag(60, 169, 47)
        expect('an essential stays in its space', tabs_of_space(), {new_tab, 'Code', 'Design'})
        xdotool('key', 'ctrl+alt+1')
        expect('an essential is in the other space, too', tabs_of_space(), {new_tab, 'Design'})
        # The tile, and the line below it.
        drag(60, 85, 112)
        expect('a pinned tab stays in its space', tabs_of_space(), {new_tab, 'Design'})
        xdotool('key', 'ctrl+alt+2')
        expect('a pinned tab is only in its space', tabs_of_space(), {new_tab, 'Code'})

        play_silence('Code')
        xdotool('key', 'ctrl+alt+1')
        expect('it plays in the background', evaluate_in('Code', 'audio.paused'), False)
        xdotool('mousemove', 77, 738, 'click', 1)
        expect('the media player pauses it', evaluate_in('Code', 'audio.paused'), True)

        xdotool('key', 'ctrl+alt+2')
        choose_from_space_menu(2)
        xdotool('type', 'coffee')
        xdotool('key', 'Return')
        # The keyboard is on the color.
        choose_from_space_menu(3)
        xdotool('key', 'Right', 'Right')
        xdotool('key', 'Escape')
        # Here it's on the first landscape, and goes to the one below.
        choose_from_space_menu(4)
        xdotool('key', 'Down')
        xdotool('key', 'Escape')
        expect('a new tab lets the landscape through',
               evaluate_in(new_tab, 'getComputedStyle(document.body).backgroundColor'),
               'rgba(0, 0, 0, 0)')
        # The plain one is next to it, and its colors are below.
        xdotool('key', 'ctrl+alt+1')
        choose_from_space_menu(4)
        xdotool('key', 'Right')
        xdotool('key', 'Tab')
        xdotool('key', 'Right')
        xdotool('key', 'Escape')
        browser.quit()

        with open(f'{profile}/Default/Preferences', encoding='utf-8') as file:
            other_space, space = json.load(file)['helium_loft']['spaces']
        expect('a space has an icon', space['icon'], 'coffee')
        expect('a space has a theme', len(space['theme']['colors']), 1)
        expect('its color can be changed', space['theme']['colors'][0] == 0x4691C3, False)
        expect('a space has a landscape', space['new_tab'], 'Path')
        expect('new tabs can be plain', other_space['new_tab'], 'Plain')
        expect('their color can be changed', other_space['new_tab_color'], 4)


if __name__ == '__main__':
    main()
