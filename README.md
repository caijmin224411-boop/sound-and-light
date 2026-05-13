# sound-and-light

## Offline voice commands

This project now includes a local offline voice-command bridge for the ESP32 light controller:

- Script: [tools/voice_command_recognizer.py](C:/Users/66/sound%20and%20light/tools/voice_command_recognizer.py)
- Dependencies: [tools/requirements-voice.txt](C:/Users/66/sound%20and%20light/tools/requirements-voice.txt)

Suggested flow:

1. Download a local Chinese Vosk model to your computer.
2. Install the Python packages from `tools/requirements-voice.txt`.
3. Keep the ESP32 connected on `COM3`.
4. Run:

```bash
python tools/voice_command_recognizer.py --model "C:\path\to\vosk-model"
```

Recognized phrases and sent commands:

- `开灯` -> `LIGHT_ON`
- `关灯` -> `LIGHT_OFF`
- `手动` -> `MANU`
- `自动` -> `AUTO`
- `频谱` / `拾音` / `音乐` -> `VOCAL`
- `红色` -> `RED`
- `绿色` -> `GREEN`
- `蓝色` -> `BLUE`
- `白色` -> `WHITE`
- `加亮` / `高亮` -> `BRIGHT_UP`
- `减亮` / `低亮` -> `BRIGHT_DOWN`

Notes:

- This path keeps recognition fully local on the computer, without cloud APIs.
- The ESP32 firmware does not need a new protocol; it already understands these serial commands.
- If we later move to Espressif `ESP-SR`, this command set can stay the same.
