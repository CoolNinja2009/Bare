"""Goes idle, gets a Ctrl+C a second later, and prints how long it took to notice."""
import signal
import sys
import threading
import time

import bare

sent = 0.0


def send():
    global sent
    sent = time.monotonic()
    signal.raise_signal(signal.SIGINT)


def ui():
    global started
    bare.text("idle")
    if not started:
        started = True
        threading.Timer(1.0, send).start()
        late = threading.Timer(4.0, bare.lib.bare_wake)         # so that a failure ends too
        late.daemon = True
        late.start()


started = False
bare.window_cpu(True)       # the GPU would wake the app when it is ready
if not bare.window(300, 200, "interrupt"):
    print("no window")
    sys.exit()
before = signal.set_wakeup_fd(-1)
signal.set_wakeup_fd(before)
if sys.argv[1] == "own":            # an app that only wants to know about it goes on
    handled = 0

    def own(number, where):
        global handled
        handled = time.monotonic()

    def until_later():
        ui()
        if handled and time.monotonic() - handled > 0.3:
            print("handled, went on".replace(",", ""))
            bare.quit_loop()
        elif handled:
            bare.wake_in(0.1)
    signal.signal(signal.SIGINT, own)
    bare.run(until_later)
    assert signal.getsignal(signal.SIGINT) is own
    bare.quit()
    sys.exit()
try:
    if sys.argv[1] == "run":
        bare.run(ui)
    else:
        while bare.frame():
            ui()
except KeyboardInterrupt:
    print("interrupted after", time.monotonic() - sent)
bare.quit()
assert signal.set_wakeup_fd(-1) == before, "quit() has to leave the descriptor as it was"
