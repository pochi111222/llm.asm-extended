STEP259 RC3 Windows host testbed. Copy this directory to a working directory. Python 3.11; pip install pywin32 psutil. Use the actual VM IP/port and the correct model ID; keep the GUI disconnected from the serial pipe during the run. Example (replace the documentation IP):
python run_release.py http://192.0.2.10:8080 --model qwen3-1.7b --rounds 20
python run_release.py --help
Public source is the original RC3 tool version. The internal lightweight Gemma test package used 5 rounds, no short-connection test and 6 concurrent cases; consult available options before selecting a run. No private logs are bundled.
