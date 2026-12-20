#!/usr/bin/env python3
"""Capture a Flipper framebuffer and optionally send keys over USB RPC.

Dependencies: pyserial, pillow, protobuf and generated *_pb2 modules. During Potenz
 development the generated modules live in /tmp/opencode/potenz-python.
"""
import argparse
import os
import sys
import time

sys.path.insert(0, os.environ.get("POTENZ_PROTO_PATH", "/tmp/opencode/potenz-python"))

import serial
from PIL import Image
import flipper_pb2
import gui_pb2


def varint(value):
    out = bytearray()
    while value > 0x7F:
        out.append((value & 0x7F) | 0x80)
        value >>= 7
    out.append(value)
    return bytes(out)


class Rpc:
    def __init__(self, port):
        self.serial = serial.Serial(port, 115200, timeout=5)
        time.sleep(0.3)
        self.serial.reset_input_buffer()
        self.serial.write(b"start_rpc_session\r")
        self.serial.flush()
        time.sleep(0.2)
        # Discard the CLI command echo; everything after this is protobuf-delimited.
        self.serial.reset_input_buffer()
        self.command_id = 0

    def send(self, message):
        payload = message.SerializeToString()
        self.serial.write(varint(len(payload)) + payload)
        self.serial.flush()

    def request(self, field, value=None):
        self.command_id += 1
        message = flipper_pb2.Main(command_id=self.command_id)
        if value is None:
            getattr(message, field).SetInParent()
        else:
            getattr(message, field).CopyFrom(value)
        self.send(message)
        return self.command_id

    def receive(self):
        length = 0
        shift = 0
        while True:
            raw = self.serial.read(1)
            if not raw:
                raise TimeoutError("Timed out waiting for RPC message")
            byte = raw[0]
            length |= (byte & 0x7F) << shift
            if not byte & 0x80:
                break
            shift += 7
            if shift > 28:
                raise ValueError("Invalid RPC length")
        payload = bytearray()
        while len(payload) < length:
            chunk = self.serial.read(length - len(payload))
            if not chunk:
                raise TimeoutError("Timed out waiting for RPC payload")
            payload.extend(chunk)
        message = flipper_pb2.Main()
        message.ParseFromString(payload)
        return message

    def key(self, name):
        key = getattr(gui_pb2, name.upper())
        # RPC injects GUI events directly, so include the SHORT event that the
        # physical input driver would synthesize between press and release.
        for event_type in (gui_pb2.PRESS, gui_pb2.SHORT, gui_pb2.RELEASE):
            request = gui_pb2.SendInputEventRequest(key=key, type=event_type)
            self.request("gui_send_input_event_request", request)
            time.sleep(0.07)
        time.sleep(0.35)

    def close(self):
        try:
            self.request("stop_session")
        finally:
            self.serial.close()


def save_frame(frame, path, scale):
    data = frame.data
    if len(data) != 1024:
        raise ValueError(f"Expected 1024 framebuffer bytes, got {len(data)}")
    image = Image.new("1", (128, 64), 1)
    pixels = image.load()
    for y in range(64):
        for x in range(128):
            pixels[x, y] = 0 if data[(y // 8) * 128 + x] & (1 << (y % 8)) else 1
    if scale != 1:
        image = image.resize((128 * scale, 64 * scale), Image.Resampling.NEAREST)
    image.save(path)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", default="/dev/ttyACM0")
    parser.add_argument("--out", default="/tmp/opencode/potenz-screen.png")
    parser.add_argument("--scale", type=int, default=4)
    parser.add_argument(
        "--keys", default="", help="Comma-separated UP,DOWN,LEFT,RIGHT,OK,BACK"
    )
    parser.add_argument("--wait", type=float, default=1.0)
    args = parser.parse_args()

    rpc = Rpc(args.port)
    try:
        for key in filter(None, args.keys.split(",")):
            rpc.key(key)
        rpc.request("gui_start_screen_stream_request")
        time.sleep(args.wait)
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline:
            message = rpc.receive()
            if message.HasField("gui_screen_frame"):
                save_frame(message.gui_screen_frame, args.out, args.scale)
                print(args.out)
                break
        else:
            raise TimeoutError("No screen frame received")
        rpc.request("gui_stop_screen_stream_request")
    finally:
        rpc.close()


if __name__ == "__main__":
    main()
