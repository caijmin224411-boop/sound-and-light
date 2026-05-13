import argparse
import json
import queue
import sys
import time
from pathlib import Path

import serial
import sounddevice as sd
from vosk import KaldiRecognizer, Model


COMMAND_ALIASES = {
    "开灯": "LIGHT_ON",
    "关灯": "LIGHT_OFF",
    "手动": "MANU",
    "自动": "AUTO",
    "频谱": "VOCAL",
    "拾音": "VOCAL",
    "音乐": "VOCAL",
    "红色": "RED",
    "绿色": "GREEN",
    "蓝色": "BLUE",
    "白色": "WHITE",
    "加亮": "BRIGHT_UP",
    "高亮": "BRIGHT_UP",
    "减亮": "BRIGHT_DOWN",
    "低亮": "BRIGHT_DOWN",
}


GRAMMAR = list(COMMAND_ALIASES.keys())


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Offline speech command bridge for the sound-and-light ESP32 project."
    )
    parser.add_argument(
        "--model",
        help="Path to a local Vosk model directory.",
    )
    parser.add_argument(
        "--port",
        default="COM3",
        help="Serial port connected to the ESP32. Default: COM3",
    )
    parser.add_argument(
        "--baud",
        type=int,
        default=115200,
        help="Serial baud rate. Default: 115200",
    )
    parser.add_argument(
        "--samplerate",
        type=int,
        default=16000,
        help="Microphone sample rate. Default: 16000",
    )
    parser.add_argument(
        "--device",
        type=int,
        help="Optional input device index for sounddevice.",
    )
    parser.add_argument(
        "--cooldown",
        type=float,
        default=1.2,
        help="Minimum seconds between repeated command sends. Default: 1.2",
    )
    parser.add_argument(
        "--debug",
        action="store_true",
        help="Print unmatched recognition text for tuning commands.",
    )
    parser.add_argument(
        "--confirm-count",
        type=int,
        default=1,
        help="Require this many consecutive matches before sending. Default: 1",
    )
    parser.add_argument(
        "--list-devices",
        action="store_true",
        help="Print available audio devices and exit.",
    )
    return parser.parse_args()


def list_devices() -> None:
    text = str(sd.query_devices())
    safe_text = text.encode(sys.stdout.encoding or "utf-8", errors="replace").decode(
        sys.stdout.encoding or "utf-8", errors="replace"
    )
    print(safe_text)


def open_serial(port: str, baud: int) -> serial.Serial:
    ser = serial.Serial(port=port, baudrate=baud, timeout=1)
    time.sleep(2.0)
    return ser


def normalize_text(text: str) -> str:
    return "".join(text.strip().split())


def resolve_command(text: str) -> str | None:
    normalized = normalize_text(text)
    direct = COMMAND_ALIASES.get(normalized)
    if direct:
        return direct

    for phrase, command in COMMAND_ALIASES.items():
        if phrase in normalized:
            return command

    return None


def send_command(ser: serial.Serial, command: str) -> None:
    payload = f"{command}\n".encode("utf-8")
    ser.write(payload)
    ser.flush()


def microphone_stream(args: argparse.Namespace, recognizer: KaldiRecognizer, ser: serial.Serial) -> None:
    audio_queue: queue.Queue[bytes] = queue.Queue()
    last_sent_command = ""
    last_sent_time = 0.0
    pending_command = ""
    pending_count = 0
    last_debug_text = ""

    def callback(indata, frames, time_info, status) -> None:
        if status:
            print(status, file=sys.stderr)
        audio_queue.put(bytes(indata))

    stream = sd.RawInputStream(
        samplerate=args.samplerate,
        blocksize=8000,
        device=args.device,
        dtype="int16",
        channels=1,
        callback=callback,
    )

    with stream:
        print("Voice command recognition started.")
        print(f"Listening on {args.port}. Available commands: {', '.join(GRAMMAR)}")
        while True:
            data = audio_queue.get()
            if recognizer.AcceptWaveform(data):
                result = json.loads(recognizer.Result())
            else:
                result = json.loads(recognizer.PartialResult())

            spoken = result.get("text") or result.get("partial") or ""
            if not spoken:
                continue

            command = resolve_command(spoken)
            if command is None:
                if args.debug and spoken != last_debug_text:
                    print(f"Unmatched: {spoken}")
                    last_debug_text = spoken
                pending_command = ""
                pending_count = 0
                continue

            if command == pending_command:
                pending_count += 1
            else:
                pending_command = command
                pending_count = 1

            if pending_count < args.confirm_count:
                if args.debug and spoken != last_debug_text:
                    print(f"Candidate: {spoken} -> {command} ({pending_count}/{args.confirm_count})")
                    last_debug_text = spoken
                continue

            now = time.time()
            if command == last_sent_command and now - last_sent_time < args.cooldown:
                continue

            print(f"Heard: {spoken} -> {command}")
            send_command(ser, command)
            last_sent_command = command
            last_sent_time = now


def main() -> int:
    args = parse_args()

    if args.list_devices:
        list_devices()
        return 0

    if not args.model:
        print("--model is required unless --list-devices is used.", file=sys.stderr)
        return 1

    model_path = Path(args.model)
    if not model_path.exists():
        print(f"Model path not found: {model_path}", file=sys.stderr)
        return 1

    try:
        model = Model(str(model_path))
        recognizer = KaldiRecognizer(
            model,
            args.samplerate,
            json.dumps(GRAMMAR, ensure_ascii=False),
        )
        recognizer.SetWords(False)
        with open_serial(args.port, args.baud) as ser:
            microphone_stream(args, recognizer, ser)
    except KeyboardInterrupt:
        print("\nStopped.")
        return 0
    except serial.SerialException as exc:
        print(f"Serial error: {exc}", file=sys.stderr)
        return 1
    except Exception as exc:  # Keep the launcher friendly during setup.
        print(f"Startup failed: {exc}", file=sys.stderr)
        return 1

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
