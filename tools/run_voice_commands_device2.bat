@echo off
setlocal
set ROOT=D:\sound-and-light-voice
set MODEL=%ROOT%\models\vosk-model-small-cn-0.22
set PYTHON=%ROOT%\venv\Scripts\python.exe
set SCRIPT=C:\Users\66\sound and light\tools\voice_command_recognizer.py

"%PYTHON%" -u "%SCRIPT%" --model "%MODEL%" --port COM3 --device 2 --debug --confirm-count 2
