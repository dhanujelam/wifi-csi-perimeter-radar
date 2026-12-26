import ctypes
import os
import subprocess
import sys
import time

import serial

STATE_NAMES = ["Finding nodes", "Step back", "Learning", "Clear", "Human", "Elephant", "No signal"]
STATE_LARGE = 5
SOUND_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "alarm.mp3")


def read_state(line):
    fields = line.split(",")
    if fields[0] != "S" or len(fields) < 5:
        return None
    try:
        return int(fields[2]), fields[4] == "1"
    except ValueError:
        return None


class Siren:
    def __init__(self):
        self.process = None
        if os.name == "nt":
            self.windows_sound(f'open "{SOUND_FILE}" type mpegvideo alias siren')

    def windows_sound(self, command):
        result = ctypes.create_unicode_buffer(128)
        ctypes.windll.winmm.mciSendStringW(command, result, len(result), None)
        return result.value

    def start(self):
        if os.name == "nt":
            if self.windows_sound("status siren mode") != "playing":
                self.windows_sound("play siren from 0")
        elif self.process is None or self.process.poll() is not None:
            self.process = subprocess.Popen(["ffplay", "-nodisp", "-autoexit", "-loglevel", "quiet", SOUND_FILE])

    def stop(self):
        if os.name == "nt":
            self.windows_sound("stop siren")
        elif self.process and self.process.poll() is None:
            self.process.terminate()


def listen(port):
    connection = serial.Serial()
    connection.port = port
    connection.baudrate = 115200
    connection.timeout = 1
    connection.dtr = False
    connection.rts = False
    connection.open()
    print(f"Connected to {port}. The alarm sounds only for an elephant.")
    previous_state = None
    siren = Siren()
    while True:
        status = read_state(connection.readline().decode(errors="ignore").strip())
        if status is None:
            continue
        state, silenced = status
        if state != previous_state and 0 <= state < len(STATE_NAMES):
            print(time.strftime("%H:%M:%S"), STATE_NAMES[state])
            previous_state = state
        if state == STATE_LARGE and not silenced:
            siren.start()
        else:
            siren.stop()


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("Usage: python alert_listener.py /dev/ttyUSB0")
    try:
        listen(sys.argv[1])
    except KeyboardInterrupt:
        pass
